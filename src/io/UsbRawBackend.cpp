// SPDX-License-Identifier: MPL-2.0
// IOViewPro — raw USB backend implementation (libusb).
#include "io/UsbRawBackend.h"

#include <QCoreApplication>

#include <libusb.h>

namespace ioview {

namespace {
QString hex4(quint16 v)
{
    return QStringLiteral("%1").arg(v, 4, 16, QChar(u'0')).toUpper();
}
} // namespace

UsbRawBackend::UsbRawBackend(UsbSettings settings, QObject *parent)
    : AbstractPort(parent)
    , m_settings(settings)
{
}

UsbRawBackend::~UsbRawBackend()
{
    close();
}

QString UsbRawBackend::displayName() const
{
    QString name = QStringLiteral("USB %1:%2").arg(hex4(m_settings.vid), hex4(m_settings.pid));
    const QString &serial = m_serial.isEmpty() ? m_settings.serial : m_serial;
    if (!serial.isEmpty())
        name += QStringLiteral(" (%1)").arg(serial);
    return name;
}

bool UsbRawBackend::isOpen() const
{
    return m_open.load();
}

QString UsbRawBackend::extraStatus() const
{
    if (!isOpen()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_lastError;
    }
    return QStringLiteral("USB %1:%2 iface %3 EP IN %4 OUT %5")
        .arg(hex4(m_settings.vid), hex4(m_settings.pid))
        .arg(m_interface)
        .arg(QStringLiteral("%1").arg(m_inEndpoint, 2, 16, QChar(u'0')).toUpper(),
             QStringLiteral("%1").arg(m_outEndpoint, 2, 16, QChar(u'0')).toUpper());
}

void UsbRawBackend::fail(const QString &message)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_lastError = message;
    }
    emit errorOccurred(message);
}

int UsbRawBackend::controlTransfer(quint8 requestType, quint8 request, quint16 value, quint16 index,
                                   QByteArray &data, int timeoutMs)
{
    libusb_device_handle *handle = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        handle = m_handle;
    }
    if (!handle || !m_open.load())
        return LIBUSB_ERROR_NO_DEVICE;
    const int r = libusb_control_transfer(handle, requestType, request, value, index,
                                          reinterpret_cast<unsigned char *>(data.data()), data.size(), timeoutMs);
    if (r < 0) {
        fail(QCoreApplication::translate("UsbRaw", "Control transfer failed (%1).").arg(QString::fromLatin1(libusb_error_name(r))));
        return r;
    }
    data.resize(r);
    return r;
}

int UsbRawBackend::resolveEndpoints(libusb_device *dev, int &interfaceOut, quint8 &inOut, quint8 &outOut,
                                    QString *error)
{
    libusb_config_descriptor *config = nullptr;
    if (libusb_get_config_descriptor(dev, 0, &config) != LIBUSB_SUCCESS) {
        if (error)
            *error = QCoreApplication::translate("UsbRaw", "Cannot read USB configuration descriptor.");
        return -1;
    }
    const auto transferType = static_cast<quint8>(m_settings.transferType);
    int foundInterface = -1;
    quint8 foundIn = 0, foundOut = 0;
    for (int i = 0; i < config->bNumInterfaces; ++i) {
        const libusb_interface &iface = config->interface[i];
        if (m_settings.interfaceNumber >= 0 && iface.altsetting[0].bInterfaceNumber != m_settings.interfaceNumber)
            continue;
        for (int a = 0; a < iface.num_altsetting; ++a) {
            const libusb_interface_descriptor &alt = iface.altsetting[a];
            quint8 inEp = 0, outEp = 0;
            for (int e = 0; e < alt.bNumEndpoints; ++e) {
                const libusb_endpoint_descriptor &ep = alt.endpoint[e];
                if (ep.bmAttributes != transferType)
                    continue;
                if (ep.bEndpointAddress & LIBUSB_ENDPOINT_IN)
                    inEp = ep.bEndpointAddress;
                else
                    outEp = ep.bEndpointAddress;
            }
            if (inEp && outEp) {
                foundInterface = alt.bInterfaceNumber;
                foundIn = inEp;
                foundOut = outEp;
                break;
            }
        }
        if (foundInterface >= 0)
            break;
    }
    libusb_free_config_descriptor(config);

    if (foundInterface < 0) {
        if (error)
            *error = QCoreApplication::translate("UsbRaw", "No USB interface with matching IN/OUT endpoints.");
        return -1;
    }
    interfaceOut = foundInterface;
    inOut = m_settings.inEndpoint ? m_settings.inEndpoint : foundIn;
    outOut = m_settings.outEndpoint ? m_settings.outEndpoint : foundOut;
    return 0;
}

bool UsbRawBackend::open()
{
    // Same join-before-reassign rule as the serial backend.
    if (m_reader.joinable() && !m_open.load())
        m_reader.join();

    // Not a lock_guard: fail() and opened() re-enter this object.
    std::unique_lock<std::mutex> lock(m_mutex);
    if (m_open.load())
        return true;

    libusb_context *ctx = nullptr;
    int r = libusb_init(&ctx);
    if (r != LIBUSB_SUCCESS) {
        lock.unlock();
        fail(QCoreApplication::translate("UsbRaw", "libusb_init failed (%1).").arg(QString::fromLatin1(libusb_error_name(r))));
        return false;
    }

    libusb_device **devices = nullptr;
    const ssize_t count = libusb_get_device_list(ctx, &devices);
    if (count < 0) {
        libusb_exit(ctx);
        lock.unlock();
        fail(QCoreApplication::translate("UsbRaw", "Cannot enumerate USB devices (%1).").arg(QString::fromLatin1(libusb_error_name((int)count))));
        return false;
    }

    libusb_device_handle *handle = nullptr;
    libusb_device *matched = nullptr;
    QString matchedSerial;
    for (ssize_t i = 0; i < count; ++i) {
        libusb_device_descriptor desc{};
        if (libusb_get_device_descriptor(devices[i], &desc) != LIBUSB_SUCCESS)
            continue;
        if (desc.idVendor != m_settings.vid || desc.idProduct != m_settings.pid)
            continue;
        libusb_device_handle *candidate = nullptr;
        if (libusb_open(devices[i], &candidate) != LIBUSB_SUCCESS)
            continue;
        QString serial;
        if (desc.iSerialNumber) {
            char buf[128] = {};
            if (libusb_get_string_descriptor_ascii(candidate, desc.iSerialNumber,
                                                   reinterpret_cast<unsigned char *>(buf), sizeof(buf)) > 0)
                serial = QString::fromLatin1(buf);
        }
        if (!m_settings.serial.isEmpty() && serial != m_settings.serial) {
            libusb_close(candidate);
            continue;
        }
        handle = candidate;
        matched = devices[i];
        matchedSerial = serial;
        break;
    }
    libusb_free_device_list(devices, 1);

    if (!handle) {
        libusb_exit(ctx);
        lock.unlock();
        fail(QCoreApplication::translate("UsbRaw", "USB device %1:%2 not found.")
                 .arg(hex4(m_settings.vid), hex4(m_settings.pid)));
        return false;
    }

    int interfaceNumber = -1;
    quint8 inEp = 0, outEp = 0;
    QString resolveError;
    if (resolveEndpoints(matched, interfaceNumber, inEp, outEp, &resolveError) != 0) {
        libusb_close(handle);
        libusb_exit(ctx);
        lock.unlock();
        fail(resolveError);
        return false;
    }

    // Best effort: many devices run on configuration 1 already; failure here
    // (already configured / permission) must not abort the open.
    libusb_set_configuration(handle, 1);

    r = libusb_claim_interface(handle, interfaceNumber);
    if (r != LIBUSB_SUCCESS) {
        lock.unlock();
        const QString why = QString::fromLatin1(libusb_error_name(r));
        libusb_close(handle);
        libusb_exit(ctx);
        fail(QCoreApplication::translate("UsbRaw", "Cannot claim USB interface %1 (%2). Close other tools using the device.")
                 .arg(interfaceNumber).arg(why));
        return false;
    }

    m_ctx = ctx;
    m_handle = handle;
    m_interface = interfaceNumber;
    m_inEndpoint = inEp;
    m_outEndpoint = outEp;
    m_serial = matchedSerial;
    m_lastError.clear();
    m_stop.store(false);
    m_open.store(true);
    m_reader = std::thread(&UsbRawBackend::readerLoop, this);
    lock.unlock(); // slots may call back into this object
    emit opened();
    return true;
}

void UsbRawBackend::close()
{
    const bool wasOpen = m_open.exchange(false);
    m_stop.store(true);
    libusb_device_handle *handle = nullptr;
    libusb_context *ctx = nullptr;
    int iface = -1;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        handle = m_handle;
        ctx = m_ctx;
        iface = m_interface;
        m_handle = nullptr;
        m_ctx = nullptr;
        m_interface = -1;
    }
    if (m_reader.joinable())
        m_reader.join(); // reader polls with a 100 ms timeout: exits promptly
    if (handle) {
        if (iface >= 0)
            libusb_release_interface(handle, iface);
        libusb_close(handle); // close AFTER join so the handle stays valid until reader exits
    }
    if (ctx)
        libusb_exit(ctx);
    if (wasOpen)
        emit closed();
}

qint64 UsbRawBackend::write(const QByteArray &data)
{
    qint64 written = -1;
    QString error;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_handle || !m_open.load())
            return -1;
        const auto transfer = (m_settings.transferType == LIBUSB_TRANSFER_TYPE_INTERRUPT)
            ? &libusb_interrupt_transfer
            : &libusb_bulk_transfer;
        qint64 total = 0;
        while (total < data.size()) {
            int transferred = 0;
            const int r = transfer(m_handle, m_outEndpoint,
                                   reinterpret_cast<unsigned char *>(const_cast<char *>(data.constData() + total)),
                                   static_cast<int>(data.size() - total), &transferred, 2000);
            if (r != LIBUSB_SUCCESS) {
                if (r == LIBUSB_ERROR_INTERRUPTED)
                    continue;
                error = QString::fromLatin1(libusb_error_name(r));
                break;
            }
            if (transferred == 0)
                break;
            total += transferred;
        }
        written = total;
    }
    if (written == 0 && !error.isEmpty()) {
        fail(QCoreApplication::translate("UsbRaw", "Write failed: %1.").arg(error));
        return -1;
    }
    emit bytesWritten(written);
    return written;
}

void UsbRawBackend::readerLoop()
{
    unsigned char buf[4096];
    const auto transfer = (m_settings.transferType == LIBUSB_TRANSFER_TYPE_INTERRUPT)
        ? &libusb_interrupt_transfer
        : &libusb_bulk_transfer;
    while (!m_stop.load()) {
        libusb_device_handle *handle = nullptr;
        quint8 inEp = 0;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            handle = m_handle;
            inEp = m_inEndpoint;
        }
        if (!handle)
            break;
        int transferred = 0;
        const int r = transfer(handle, inEp, buf, static_cast<int>(sizeof(buf)), &transferred, 100);
        if (m_stop.load())
            break;
        if (r == LIBUSB_SUCCESS) {
            if (transferred > 0)
                emit bytesReceived(QByteArray(reinterpret_cast<const char *>(buf), transferred), displayName());
            continue;
        }
        if (r == LIBUSB_ERROR_TIMEOUT || r == LIBUSB_ERROR_INTERRUPTED)
            continue; // idle polling quantum
        // Device gone or broken pipe: report and close, like the serial path.
        fail(QCoreApplication::translate("UsbRaw", "USB device removed (%1).").arg(QString::fromLatin1(libusb_error_name(r))));
        m_open.store(false);
        emit closed();
        return;
    }
}

} // namespace ioview

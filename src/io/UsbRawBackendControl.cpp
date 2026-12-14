// SPDX-License-Identifier: MPL-2.0
// IOViewPro — UsbRawBackend control transfers + endpoint resolution.
#include "io/UsbRawBackend.h"

#include <QCoreApplication>

#include <libusb.h>

namespace ioview {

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

} // namespace ioview


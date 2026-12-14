// SPDX-License-Identifier: MPL-2.0
// IOViewPro — raw USB transport backend (libusb bulk/interrupt transfers).
// Compiled only with IOVIEW_ENABLE_LIBUSB=ON (IOVIEW_HAVE_LIBUSB).
#pragma once

#include "core/PortSettings.h"
#include "io/AbstractPort.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

struct libusb_context;
struct libusb_device;
struct libusb_device_handle;

namespace ioview {

/// Raw USB device transport without a kernel serial driver.
/// The device is matched by VID/PID (+ optional serial), one interface is
/// claimed, and bulk (or interrupt) IN/OUT endpoints carry the byte stream
/// exactly like a serial port. Control transfers stay available to callers
/// (programmer features) via controlTransfer().
class UsbRawBackend : public AbstractPort {
    Q_OBJECT
public:
    explicit UsbRawBackend(UsbSettings settings, QObject *parent = nullptr);
    ~UsbRawBackend() override;

    QString displayName() const override;
    PortType type() const override { return PortType::Usb; }
    bool isOpen() const override;
    QString extraStatus() const override;

    bool open() override;
    void close() override;
    qint64 write(const QByteArray &data) override;

    /// One control transfer on the open device. Returns bytes transferred,
    /// or a negative libusb error code (also stored in extraStatus()).
    int controlTransfer(quint8 requestType, quint8 request, quint16 value, quint16 index,
                        QByteArray &data, int timeoutMs = 1000);

private:
    void readerLoop();
    void fail(const QString &message);
    /// Interface/endpoint resolution against the open device's descriptor.
    int resolveEndpoints(struct libusb_device *dev, int &interfaceOut, quint8 &inOut, quint8 &outOut,
                         QString *error);

    UsbSettings m_settings;
    mutable std::mutex m_mutex;
    libusb_context *m_ctx = nullptr;
    libusb_device_handle *m_handle = nullptr;
    int m_interface = -1;
    quint8 m_inEndpoint = 0;
    quint8 m_outEndpoint = 0;
    QString m_serial; ///< Serial read back from the device (empty until open).
    std::thread m_reader;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_open{false};
    QString m_lastError;
};

} // namespace ioview

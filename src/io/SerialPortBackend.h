// SPDX-License-Identifier: MPL-2.0
// IOViewPro — native serial backend (Win32 overlapped-free reader + POSIX termios).
#pragma once

#include "core/PortSettings.h"
#include "io/AbstractPort.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace ioview {

/// Discovered serial port (enumerator output).
struct SerialPortInfo {
    QString portName;      ///< "COM3" / "/dev/ttyUSB0".
    QString description;   ///< Friendly name for the combo box.
    QString hardwareId;    ///< "USB VID:PID=1A86:7523" or "" when unknown.
    QString chipLabel;     ///< Known USB-UART bridge, e.g. "CH340", "" if unrecognised.
    quint16 vid = 0;
    quint16 pid = 0;
    bool isUsb = false;
};

/// Low-level serial transport without QtSerialPort.
///
/// Windows: CreateFile on \\.\COMx + DCB + dedicated blocking reader thread.
/// POSIX:   open + termios + reader thread. Both paths coalesce into the same
/// AbstractPort signals so Session stays transport-agnostic.
class SerialPortBackend : public AbstractPort {
    Q_OBJECT
public:
    explicit SerialPortBackend(SerialSettings settings, QObject *parent = nullptr);
    ~SerialPortBackend() override;

    QString displayName() const override;
    PortType type() const override { return PortType::Serial; }
    bool isOpen() const override;
    QString extraStatus() const override;

    bool open() override;
    void close() override;
    qint64 write(const QByteArray &data) override;

    // -- line control (best effort; failures surface as errorOccurred) -------
    bool setDtr(bool on);
    bool setRts(bool on);
    /// Assert BREAK for ms milliseconds (blocking, short).
    bool sendBreak(int ms = 250);
    /// Live modem-input states (CTS/DSR/DCD/RI). valid=false when closed.
    struct ModemLines {
        bool cts = false;
        bool dsr = false;
        bool dcd = false;
        bool ri = false;
        bool valid = false;
    };
    ModemLines modemLines() const;
    SerialSettings settings() const { return m_settings; }

private:
    void readerLoop();
    void fail(const QString &message);

    SerialSettings m_settings;
    mutable std::mutex m_mutex;
#ifdef Q_OS_WIN
    HANDLE m_handle = INVALID_HANDLE_VALUE;
#else
    int m_fd = -1;
#endif
    std::thread m_reader;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_open{false};
    QString m_lastError;
};

} // namespace ioview

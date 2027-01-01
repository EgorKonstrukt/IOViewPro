// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Windows serial backend (CreateFile/DCB + blocking reader thread).
#include "io/SerialPortBackend.h"

#include <QCoreApplication>
#include <QThread>

namespace ioview {

// -- Windows -----------------------------------------------------------------
// Blocking ReadFile with short timeouts so the reader thread wakes regularly
// and notices m_stop without overlapped I/O complexity. Throughput is ample
// for MCU rates (tested beyond 1 Mbit/s); the UI batching stage dominates cost.

bool SerialPortBackend::open()
{
    // A reader that exited by itself (device removed) leaves a joinable
    // std::thread behind. Assigning a new thread over it calls std::terminate,
    // so reap it before reconnecting.
    if (m_reader.joinable() && !m_open.load())
        m_reader.join();

    // Not a lock_guard: fail() and the opened() signal both re-enter this
    // object (direct slots call modemLines()/close()), so the lock must be
    // released before either of them runs.
    std::unique_lock<std::mutex> lock(m_mutex);
    if (m_open.load())
        return true;
    // Stale handle from the reader's device-removal exit path: close it before
    // CreateFile replaces it (otherwise the handle leaks on every reconnect).
    if (m_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(m_handle);
        m_handle = INVALID_HANDLE_VALUE;
    }

    const QString winPath = (m_settings.portName.startsWith(QStringLiteral("\\\\.")))
        ? m_settings.portName
        : QStringLiteral("\\\\.\\") + m_settings.portName;

    HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(winPath.utf16()), GENERIC_READ | GENERIC_WRITE, 0,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        lock.unlock();
        fail(QCoreApplication::translate("Serial", "Cannot open %1 (Win32 error %2). Close other terminal programs.")
                 .arg(m_settings.portName)
                 .arg(e));
        return false;
    }

    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) {
        CloseHandle(h);
        lock.unlock();
        fail(QCoreApplication::translate("Serial", "GetCommState failed on %1.").arg(m_settings.portName));
        return false;
    }
    dcb.BaudRate = static_cast<DWORD>(m_settings.baudRate);
    dcb.ByteSize = static_cast<BYTE>(qBound(5, m_settings.dataBits, 8));
    dcb.Parity = static_cast<BYTE>(qBound(0, m_settings.parity, 4) == 0 ? NOPARITY
        : qBound(0, m_settings.parity, 4) == 1                          ? ODDPARITY
        : qBound(0, m_settings.parity, 4) == 2                          ? EVENPARITY
        : qBound(0, m_settings.parity, 4) == 3                          ? MARKPARITY
                                                                        : SPACEPARITY);
    // TWOSTOPBITS valid only for 5-bit frames; clamp to ONESTOPBIT otherwise
    dcb.StopBits = (m_settings.stopBits == 2 && qBound(5, m_settings.dataBits, 8) == 5) ? TWOSTOPBITS : ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fAbortOnError = FALSE;
    // Flow control.
    if (m_settings.flowControl == 1) {
        dcb.fOutxCtsFlow = TRUE;
        dcb.fRtsControl = RTS_CONTROL_HANDSHAKE;
    } else {
        dcb.fOutxCtsFlow = FALSE;
        dcb.fRtsControl = m_settings.rts ? RTS_CONTROL_ENABLE : RTS_CONTROL_DISABLE;
    }
    dcb.fDtrControl = m_settings.dtr ? DTR_CONTROL_ENABLE : DTR_CONTROL_DISABLE;
    dcb.fOutX = dcb.fInX = (m_settings.flowControl == 2) ? TRUE : FALSE;
    dcb.XonChar = 0x11;
    dcb.XoffChar = 0x13;

    if (!SetCommState(h, &dcb)) {
        CloseHandle(h);
        lock.unlock();
        fail(QCoreApplication::translate("Serial", "Unsupported line parameters on %1 (baud %2?).")
                 .arg(m_settings.portName)
                 .arg(m_settings.baudRate));
        return false;
    }

    COMMTIMEOUTS to{};
    to.ReadIntervalTimeout = 20;
    to.ReadTotalTimeoutMultiplier = 0;
    to.ReadTotalTimeoutConstant = 100;
    to.WriteTotalTimeoutMultiplier = 0;
    to.WriteTotalTimeoutConstant = 2000;
    SetCommTimeouts(h, &to);
    SetupComm(h, 65536, 65536);
    PurgeComm(h, PURGE_TXCLEAR | PURGE_RXCLEAR);

    m_handle = h;
    m_stop.store(false);
    m_open.store(true);
    m_lastError.clear();
    m_reader = std::thread(&SerialPortBackend::readerLoop, this);
    lock.unlock(); // slots may call back into this object
    emit opened();
    return true;
}

void SerialPortBackend::close()
{
    bool wasOpen = m_open.exchange(false);
    m_stop.store(true);
    HANDLE h = INVALID_HANDLE_VALUE;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        h = m_handle;
        m_handle = INVALID_HANDLE_VALUE;
    }
    if (h != INVALID_HANDLE_VALUE) {
        CancelIoEx(h, nullptr); // unblock a pending ReadFile promptly
    }
    if (m_reader.joinable())
        m_reader.join();
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h); // close AFTER join so the handle stays valid until reader exits
    if (wasOpen)
        emit closed();
}

qint64 SerialPortBackend::write(const QByteArray &data)
{
    qint64 total = 0;
    bool failed = false;
    bool timedOut = false;
    DWORD lastError = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_handle == INVALID_HANDLE_VALUE || !m_open.load())
            return -1;
        // WriteFile may accept only part of the buffer when the per-call
        // write timeout expires at low baud rates. Loop until everything is
        // out (or no progress is possible) instead of silently dropping the
        // tail; report after the lock is released.
        while (total < data.size()) {
            DWORD n = 0;
            if (!WriteFile(m_handle, data.constData() + total, static_cast<DWORD>(data.size() - total), &n, nullptr)) {
                failed = true;
                lastError = GetLastError();
                break;
            }
            if (n == 0) {
                failed = true;
                timedOut = true;
                break;
            }
            total += n;
        }
    }
    if (failed) {
        if (timedOut)
            fail(QCoreApplication::translate("Serial", "Write timed out (flow control stalled?)."));
        else
            fail(QCoreApplication::translate("Serial", "Write failed (Win32 error %1).").arg(lastError));
        if (total == 0)
            return -1;
    }
    emit bytesWritten(total);
    return total;
}

bool SerialPortBackend::setDtr(bool on)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_handle == INVALID_HANDLE_VALUE)
        return false;
    return EscapeCommFunction(m_handle, on ? SETDTR : CLRDTR) != 0;
}

bool SerialPortBackend::setRts(bool on)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_handle == INVALID_HANDLE_VALUE)
        return false;
    return EscapeCommFunction(m_handle, on ? SETRTS : CLRRTS) != 0;
}

bool SerialPortBackend::sendBreak(int ms)
{
    HANDLE h = INVALID_HANDLE_VALUE;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_handle == INVALID_HANDLE_VALUE)
            return false;
        h = m_handle;
        if (!SetCommBreak(h))
            return false;
    }
    QThread::msleep(static_cast<unsigned long>(qBound(1, ms, 5000)));
    // close() may have closed the handle while we slept. Re-check under the
    // mutex that guards m_handle: if it still matches, ClearCommBreak runs
    // before close() can invalidate/CloseHandle it.
    bool cleared = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_handle != h)
            return false;
        cleared = ClearCommBreak(h) != 0;
    }
    if (!cleared)
        fail(QCoreApplication::translate("Serial", "Failed to clear BREAK."));
    return cleared;
}

AbstractPort::ModemLines SerialPortBackend::modemLines() const
{
    ModemLines lines;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_handle == INVALID_HANDLE_VALUE || !m_open.load())
        return lines;
    DWORD status = 0;
    if (!GetCommModemStatus(m_handle, &status))
        return lines;
    lines.cts = (status & MS_CTS_ON) != 0;
    lines.dsr = (status & MS_DSR_ON) != 0;
    lines.dcd = (status & MS_RLSD_ON) != 0;
    lines.ri = (status & MS_RING_ON) != 0;
    lines.valid = true;
    return lines;
}

void SerialPortBackend::readerLoop()
{
    BYTE buf[4096];
    while (!m_stop.load()) {
        HANDLE h;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            h = m_handle;
        }
        if (h == INVALID_HANDLE_VALUE)
            break;
        DWORD n = 0;
        const BOOL ok = ReadFile(h, buf, sizeof(buf), &n, nullptr);
        if (m_stop.load())
            break;
        if (!ok) {
            const DWORD e = GetLastError();
            if (e == ERROR_DEVICE_NOT_CONNECTED || e == ERROR_DEVICE_REMOVED || e == ERROR_NOACCESS) {
                fail(QCoreApplication::translate("Serial", "Device removed."));
                m_open.store(false);
                emit closed();
                return;
            }
            if (n == 0)
                continue; // timeout with no data — normal idle path
            // Unhandled failure — treat as fatal to avoid spinning on a possibly-invalid handle
            fail(QCoreApplication::translate("Serial", "Read failed (Win32 error %1).").arg(e));
            m_open.store(false);
            emit closed();
            return;
        }
        if (n > 0)
            emit bytesReceived(QByteArray(reinterpret_cast<char *>(buf), static_cast<int>(n)), m_settings.portName);
    }
}

} // namespace ioview


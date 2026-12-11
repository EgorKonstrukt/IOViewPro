// SPDX-License-Identifier: MPL-2.0
// IOViewPro — native serial backend implementation.
#include "io/SerialPortBackend.h"

#include <QCoreApplication>
#include <QThread>

#ifdef Q_OS_WIN
// Nothing extra: qt_windows.h already pulled in via the header.
#else
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace ioview {

SerialPortBackend::SerialPortBackend(SerialSettings settings, QObject *parent)
    : AbstractPort(parent)
    , m_settings(settings)
{
}

SerialPortBackend::~SerialPortBackend()
{
    close();
}

QString SerialPortBackend::displayName() const
{
    return QStringLiteral("%1 @ %2").arg(m_settings.portName).arg(m_settings.baudRate);
}

bool SerialPortBackend::isOpen() const
{
    return m_open.load();
}

QString SerialPortBackend::extraStatus() const
{
    if (!isOpen()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_lastError;
    }
    const char *par = "N";
    if (m_settings.parity == 1)
        par = "O";
    else if (m_settings.parity == 2)
        par = "E";
    return QStringLiteral("%1-%2-%3").arg(m_settings.dataBits).arg(QLatin1String(par)).arg(m_settings.stopBits);
}

void SerialPortBackend::fail(const QString &message)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_lastError = message;
    }
    emit errorOccurred(message);
}

#ifdef Q_OS_WIN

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
    qint64 written = -1;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_handle == INVALID_HANDLE_VALUE || !m_open.load())
            return -1;
        // WriteFile may accept only part of the buffer when the per-call
        // write timeout expires at low baud rates. Loop until everything is
        // out (or no progress is possible) instead of silently dropping the
        // tail; report after the lock is released.
        qint64 total = 0;
        bool failed = false;
        while (total < data.size()) {
            DWORD n = 0;
            if (!WriteFile(m_handle, data.constData() + total, static_cast<DWORD>(data.size() - total), &n, nullptr)) {
                failed = true;
                break;
            }
            if (n == 0) {
                failed = total == 0;
                break;
            }
            total += n;
        }
        written = (failed && total == 0) ? -1 : total;
    }
    if (written < 0) {
        fail(QCoreApplication::translate("Serial", "Write failed (device unplugged?)."));
        return -1;
    }
    emit bytesWritten(written);
    return written;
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
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_handle != h)
        return false;
    return ClearCommBreak(h) != 0;
}

SerialPortBackend::ModemLines SerialPortBackend::modemLines() const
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

#else

// -- POSIX (Linux / macOS) ----------------------------------------------------
#include <sys/ioctl.h>
namespace {
speed_t toBaud(int baud)
{
#ifdef B4000000
    switch (baud) {
    case 50:
        return B50;
    case 110:
        return B110;
    case 134:
        return B134;
    case 150:
        return B150;
    case 200:
        return B200;
    case 300:
        return B300;
    case 600:
        return B600;
    case 1200:
        return B1200;
    case 1800:
        return B1800;
    case 2400:
        return B2400;
    case 4800:
        return B4800;
    case 9600:
        return B9600;
    case 19200:
        return B19200;
    case 38400:
        return B38400;
    case 57600:
        return B57600;
    case 115200:
        return B115200;
    case 230400:
        return B230400;
    case 460800:
        return B460800;
    case 500000:
        return B500000;
    case 576000:
        return B576000;
    case 921600:
        return B921600;
#ifdef B1000000
    case 1000000:
        return B1000000;
#endif
    default:
        return B115200;
    }
#else
    (void)baud;
    return B115200;
#endif
}
} // namespace

bool SerialPortBackend::open()
{
    // Same join-before-reassign rule as the Windows path: a reader that exited
    // on its own must be reaped before a new std::thread is assigned.
    if (m_reader.joinable() && !m_open.load())
        m_reader.join();

    // Unlike a lock_guard: fail() and opened() re-enter this object.
    std::unique_lock<std::mutex> lock(m_mutex);
    if (m_open.load())
        return true;
    if (m_fd >= 0) { // stale descriptor from a self-exited reader
        ::close(m_fd);
        m_fd = -1;
    }
    const QByteArray path = m_settings.portName.toLocal8Bit();
    const int fd = ::open(path.constData(), O_RDWR | O_NOCTTY);
    if (fd < 0) {
        const QString why = QString::fromLocal8Bit(strerror(errno));
        lock.unlock();
        fail(QCoreApplication::translate("Serial", "Cannot open %1: %2.").arg(m_settings.portName, why));
        return false;
    }
    termios tio{};
    if (tcgetattr(fd, &tio) != 0) {
        ::close(fd);
        lock.unlock();
        fail(QCoreApplication::translate("Serial", "tcgetattr failed on %1.").arg(m_settings.portName));
        return false;
    }
    cfmakeraw(&tio);
    cfsetspeed(&tio, toBaud(m_settings.baudRate));
    tio.c_cflag |= CLOCAL | CREAD;
    tio.c_cflag &= ~CSIZE;
    switch (qBound(5, m_settings.dataBits, 8)) {
    case 5:
        tio.c_cflag |= CS5;
        break;
    case 6:
        tio.c_cflag |= CS6;
        break;
    case 7:
        tio.c_cflag |= CS7;
        break;
    default:
        tio.c_cflag |= CS8;
        break;
    }
    if (m_settings.parity == 0) {
        tio.c_cflag &= ~PARENB;
    } else {
        tio.c_cflag |= PARENB;
        if (m_settings.parity == 1)
            tio.c_cflag |= PARODD;
        else
            tio.c_cflag &= ~PARODD;
    }
    tio.c_cflag &= ~CSTOPB;
    if (m_settings.stopBits == 2)
        tio.c_cflag |= CSTOPB;
    if (m_settings.flowControl == 1)
        tio.c_cflag |= CRTSCTS;
    else
        tio.c_cflag &= ~CRTSCTS;
    if (m_settings.flowControl == 2)
        tio.c_iflag |= IXON | IXOFF;
    else
        tio.c_iflag &= ~(IXON | IXOFF);
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 1; // 100 ms polling quantum
    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
        ::close(fd);
        lock.unlock();
        fail(QCoreApplication::translate("Serial", "tcsetattr failed on %1.").arg(m_settings.portName));
        return false;
    }
    tcflush(fd, TCIOFLUSH);
    m_fd = fd;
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
    const bool wasOpen = m_open.exchange(false);
    m_stop.store(true);
    int fd = -1;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        fd = m_fd;
        m_fd = -1;
    }
    if (m_reader.joinable())
        m_reader.join();
    if (fd >= 0)
        ::close(fd); // close AFTER join so the fd stays valid until reader exits
    if (wasOpen)
        emit closed();
}

qint64 SerialPortBackend::write(const QByteArray &data)
{
    qint64 written = -1;
    QString error;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_fd < 0 || !m_open.load())
            return -1;
        // Loop like the Windows path: partial writes must not drop the tail.
        qint64 total = 0;
        while (total < data.size()) {
            const ssize_t n = ::write(m_fd, data.constData() + total, static_cast<size_t>(data.size() - total));
            if (n < 0) {
                if (errno == EINTR)
                    continue;
                error = QString::fromLocal8Bit(strerror(errno));
                break;
            }
            if (n == 0)
                break;
            total += n;
        }
        written = total;
    }
    if (written == 0 && !error.isEmpty()) {
        fail(QCoreApplication::translate("Serial", "Write failed: %1.").arg(error));
        return -1;
    }
    emit bytesWritten(written);
    return written;
}

bool SerialPortBackend::setDtr(bool on)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_fd < 0)
        return false;
    int bits = 0;
    if (ioctl(m_fd, TIOCMGET, &bits) != 0)
        return false;
    bits = on ? (bits | TIOCM_DTR) : (bits & ~TIOCM_DTR);
    return ioctl(m_fd, TIOCMSET, &bits) == 0;
}

bool SerialPortBackend::setRts(bool on)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_fd < 0)
        return false;
    int bits = 0;
    if (ioctl(m_fd, TIOCMGET, &bits) != 0)
        return false;
    bits = on ? (bits | TIOCM_RTS) : (bits & ~TIOCM_RTS);
    return ioctl(m_fd, TIOCMSET, &bits) == 0;
}

bool SerialPortBackend::sendBreak(int ms)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_fd < 0)
        return false;
    Q_UNUSED(ms);
    return tcsendbreak(m_fd, 0) == 0;
}

SerialPortBackend::ModemLines SerialPortBackend::modemLines() const
{
    ModemLines lines;
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_fd < 0 || !m_open.load())
        return lines;
    int bits = 0;
    if (ioctl(m_fd, TIOCMGET, &bits) != 0)
        return lines;
    lines.cts = (bits & TIOCM_CTS) != 0;
    lines.dsr = (bits & TIOCM_DSR) != 0;
    lines.dcd = (bits & TIOCM_CAR) != 0;
    lines.ri = (bits & TIOCM_RNG) != 0;
    lines.valid = true;
    return lines;
}

void SerialPortBackend::readerLoop()
{
    char buf[4096];
    while (!m_stop.load()) {
        int fd;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            fd = m_fd;
        }
        if (fd < 0)
            break;
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        const int savedErrno = errno;
        if (m_stop.load())
            break;
        if (n > 0) {
            emit bytesReceived(QByteArray(buf, static_cast<int>(n)), m_settings.portName);
        } else if (n < 0 && savedErrno != EINTR && savedErrno != EAGAIN) {
            // EIO/ENXIO/EBADF: the device is gone. Mirror the Windows path —
            // report and emit closed() so Session auto-reconnect can react,
            // instead of spinning forever on a dead descriptor.
            fail(QCoreApplication::translate("Serial", "Device removed."));
            m_open.store(false);
            emit closed();
            return;
        }
    }
}

#endif

} // namespace ioview

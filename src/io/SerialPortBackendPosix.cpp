// SPDX-License-Identifier: MPL-2.0
// IOViewPro — POSIX serial backend (termios + reader thread).
#include "io/SerialPortBackend.h"
#include "io/SerialBaud.h"

#include <QCoreApplication>
#include <QThread>

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>

namespace ioview {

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
    cfsetspeed(&tio, serialBaudCode(m_settings.baudRate));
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
    if (!error.isEmpty()) {
        fail(QCoreApplication::translate("Serial", "Write failed: %1.").arg(error));
        if (written <= 0)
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
#if defined(TIOCSBRK) && defined(TIOCCBRK)
    const int clamped = qBound(1, ms, 5000);
    int fd = -1;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_fd < 0)
            return false;
        fd = m_fd;
        if (ioctl(fd, TIOCSBRK, 0) != 0)
            return false;
    }
    QThread::msleep(static_cast<unsigned long>(clamped));
    // close() may have closed the fd while we slept; re-check under the mutex
    // that guards m_fd (mirrors the Windows path).
    bool cleared = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_fd != fd)
            return false;
        cleared = ioctl(fd, TIOCCBRK, 0) == 0;
    }
    if (!cleared)
        fail(QCoreApplication::translate("Serial", "Failed to clear BREAK."));
    return cleared;
#else
    Q_UNUSED(ms);
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_fd < 0)
        return false;
    return tcsendbreak(m_fd, 0) == 0;
#endif
}

AbstractPort::ModemLines SerialPortBackend::modemLines() const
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

} // namespace ioview


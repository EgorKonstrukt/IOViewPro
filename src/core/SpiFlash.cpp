// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SPI flash programmer (MPSSE) implementation.
#include "core/SpiFlash.h"

#include <QElapsedTimer>

namespace ioview {

namespace {
constexpr quint8 kCmdSetDataBitsLow = 0x80; // value, direction
constexpr quint8 kCmdWritePosEdge = 0x10;   // len-1 LE16, data
constexpr quint8 kCmdReadPosEdge = 0x20;    // len-1 LE16
constexpr quint8 kCmdSetClockDivisor = 0x86;
constexpr quint8 kCmdBadCommandEcho = 0xAA;
constexpr quint8 kPinDirection = 0x0D; // SK out, DO in, DI out, CS out

constexpr int kSectorSize = 4096;
constexpr int kPageSize = 256;

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}
} // namespace

bool SpiFlashProgrammer::writeRaw(const QByteArray &data, QString *error)
{
    if (!m_transport.writeAll(data)) {
        setError(error, QStringLiteral("Transport write failed."));
        return false;
    }
    return true;
}

bool SpiFlashProgrammer::readExact(int count, QByteArray *out, QString *error)
{
    QByteArray data;
    QElapsedTimer timer;
    timer.start();
    while (data.size() < count) {
        if (timer.elapsed() > 5000) {
            setError(error, QStringLiteral("Timeout reading %1 bytes (got %2).").arg(count).arg(data.size()));
            return false;
        }
        const int n = m_transport.readSome(data, count - data.size(), 200);
        if (n < 0) {
            setError(error, QStringLiteral("Transport read failed."));
            return false;
        }
    }
    if (out)
        *out = data;
    return true;
}

bool SpiFlashProgrammer::setPins(quint8 value, QString *error)
{
    QByteArray cmd;
    cmd.append(static_cast<char>(kCmdSetDataBitsLow));
    cmd.append(static_cast<char>(value));
    cmd.append(static_cast<char>(kPinDirection));
    return writeRaw(cmd, error);
}

bool SpiFlashProgrammer::csLow(QString *error)
{
    return setPins(0x00, error); // SK=0, DI=0, CS=0
}

bool SpiFlashProgrammer::csHigh(QString *error)
{
    return setPins(kCsBit, error);
}

bool SpiFlashProgrammer::writeBytes(const QByteArray &data, QString *error)
{
    int offset = 0;
    while (offset < data.size()) {
        const int chunk = qMin(data.size() - offset, 65536);
        QByteArray cmd;
        cmd.append(static_cast<char>(kCmdWritePosEdge));
        cmd.append(static_cast<char>((chunk - 1) & 0xFF));
        cmd.append(static_cast<char>(((chunk - 1) >> 8) & 0xFF));
        cmd += data.mid(offset, chunk);
        if (!writeRaw(cmd, error))
            return false;
        offset += chunk;
    }
    return true;
}

bool SpiFlashProgrammer::readBytes(int count, QByteArray *out, QString *error)
{
    QByteArray cmd;
    cmd.append(static_cast<char>(kCmdReadPosEdge));
    cmd.append(static_cast<char>((count - 1) & 0xFF));
    cmd.append(static_cast<char>(((count - 1) >> 8) & 0xFF));
    if (!writeRaw(cmd, error))
        return false;
    return readExact(count, out, error);
}

QByteArray SpiFlashProgrammer::transfer(const QByteArray &commandPhase, int readLength, bool *ok, QString *error)
{
    *ok = false;
    if (!csLow(error))
        return {};
    if (!writeBytes(commandPhase, error))
        return {};
    QByteArray data;
    if (readLength > 0 && !readBytes(readLength, &data, error))
        return {};
    if (!csHigh(error))
        return {};
    *ok = true;
    return data;
}

bool SpiFlashProgrammer::commandOnly(const QByteArray &phase, QString *error)
{
    bool ok = false;
    transfer(phase, 0, &ok, error);
    return ok;
}

bool SpiFlashProgrammer::init(int clockHz, QString *error)
{
    // Sync check: MPSSE answers a bad command with 0xFA + the command byte.
    if (!writeRaw(QByteArray(1, static_cast<char>(kCmdBadCommandEcho)), error))
        return false;
    QByteArray echo;
    if (!readExact(2, &echo, error))
        return false;
    if (static_cast<quint8>(echo[0]) != 0xFA || static_cast<quint8>(echo[1]) != kCmdBadCommandEcho) {
        setError(error, QStringLiteral("MPSSE sync failed (transport is not in MPSSE mode?). Echo was %1 %2.")
                            .arg(static_cast<quint8>(echo[0]), 2, 16, QChar(u'0'))
                            .arg(static_cast<quint8>(echo[1]), 2, 16, QChar(u'0')));
        return false;
    }
    // Clock divisor: FT2232H base clock 60 MHz -> divisor = 60M/Hz - 1.
    const int divisor = qBound(0, 60000000 / qMax(1, clockHz) - 1, 65535);
    QByteArray cmd;
    cmd.append(static_cast<char>(kCmdSetClockDivisor));
    cmd.append(static_cast<char>(divisor & 0xFF));
    cmd.append(static_cast<char>((divisor >> 8) & 0xFF));
    if (!writeRaw(cmd, error))
        return false;
    return csHigh(error);
}

bool SpiFlashProgrammer::readJedecId(QByteArray *id, QString *error)
{
    bool ok = false;
    const QByteArray data = transfer(QByteArray(1, static_cast<char>(0x9F)), 3, &ok, error);
    if (!ok)
        return false;
    if (id)
        *id = data;
    return true;
}

bool SpiFlashProgrammer::writeEnable(QString *error)
{
    return commandOnly(QByteArray(1, static_cast<char>(0x06)), error);
}

bool SpiFlashProgrammer::waitReady(QString *error, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        bool ok = false;
        const QByteArray status = transfer(QByteArray(1, static_cast<char>(0x05)), 1, &ok, error);
        if (!ok)
            return false;
        if (!status.isEmpty() && !(static_cast<quint8>(status[0]) & 0x01))
            return true; // WIP cleared
    }
    setError(error, QStringLiteral("Flash busy timeout after %1 ms.").arg(timeoutMs));
    return false;
}

bool SpiFlashProgrammer::sectorErase(quint32 address, QString *error)
{
    if (!writeEnable(error) || !waitReady(error))
        return false;
    QByteArray phase;
    phase.append(static_cast<char>(0x20));
    appendAddress(phase, address);
    return commandOnly(phase, error) && waitReady(error);
}

void SpiFlashProgrammer::appendAddress(QByteArray &out, quint32 address) const
{
    out.append(static_cast<char>((address >> 16) & 0xFF));
    out.append(static_cast<char>((address >> 8) & 0xFF));
    out.append(static_cast<char>(address & 0xFF));
}

bool SpiFlashProgrammer::readFlash(quint32 offset, int length, QByteArray *data,
                                   const std::function<void(int)> &progress, QString *error)
{
    QByteArray all;
    all.reserve(length);
    const int chunkSize = 4096;
    int done = 0;
    while (done < length) {
        const int chunk = qMin(length - done, chunkSize);
        QByteArray phase;
        phase.append(static_cast<char>(0x03));
        appendAddress(phase, offset + static_cast<quint32>(done));
        bool ok = false;
        const QByteArray part = transfer(phase, chunk, &ok, error);
        if (!ok)
            return false;
        all += part;
        done += chunk;
        if (progress)
            progress(length ? done * 100 / length : 100);
    }
    if (data)
        *data = all;
    return true;
}

bool SpiFlashProgrammer::writeImage(quint32 offset, const QByteArray &image,
                                    const std::function<void(int)> &progress, QString *error)
{
    // Erase every 4 KiB sector the image touches.
    const quint32 firstSector = offset / kSectorSize;
    const quint32 lastSector = image.isEmpty() ? firstSector : (offset + static_cast<quint32>(image.size()) - 1) / kSectorSize;
    for (quint32 sector = firstSector; sector <= lastSector; ++sector) {
        if (!sectorErase(sector * kSectorSize, error))
            return false;
    }
    // Page-program in 256-byte pages.
    int done = 0;
    while (done < image.size()) {
        const int chunk = qMin(image.size() - done, kPageSize);
        if (!writeEnable(error) || !waitReady(error))
            return false;
        QByteArray phase;
        phase.append(static_cast<char>(0x02));
        appendAddress(phase, offset + static_cast<quint32>(done));
        phase += image.mid(done, chunk);
        if (!commandOnly(phase, error) || !waitReady(error))
            return false;
        done += chunk;
        if (progress)
            progress(image.size() ? done * 100 / image.size() : 100);
    }
    return true;
}

} // namespace ioview

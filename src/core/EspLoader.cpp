// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ESP ROM loader client implementation.
#include "core/EspLoader.h"

#include <QDataStream>

namespace ioview {

namespace {
// Loader command opcodes (ESP8266/ESP32 ROM bootloader).
constexpr quint8 kCmdFlashBegin = 0x02;
constexpr quint8 kCmdFlashData = 0x03;
constexpr quint8 kCmdFlashEnd = 0x04;
constexpr quint8 kCmdSync = 0x08;
constexpr quint8 kCmdReadReg = 0x0A;
constexpr quint8 kCmdChangeBaudrate = 0x0F;

constexpr int kFlashBlockSize = 1024; // ROM loader block size (no stub)
constexpr quint8 kSlipEnd = 0xC0;
constexpr quint8 kSlipEsc = 0xDB;
constexpr quint8 kSlipEscEnd = 0xDC;
constexpr quint8 kSlipEscEsc = 0xDD;

QByteArray le32(quint32 v)
{
    QByteArray b(4, 0);
    b[0] = static_cast<char>(v & 0xFF);
    b[1] = static_cast<char>((v >> 8) & 0xFF);
    b[2] = static_cast<char>((v >> 16) & 0xFF);
    b[3] = static_cast<char>((v >> 24) & 0xFF);
    return b;
}

quint32 readLe32(const QByteArray &b, int offset)
{
    return static_cast<quint8>(b[offset]) | (static_cast<quint32>(static_cast<quint8>(b[offset + 1])) << 8)
        | (static_cast<quint32>(static_cast<quint8>(b[offset + 2])) << 16)
        | (static_cast<quint32>(static_cast<quint8>(b[offset + 3])) << 24);
}

void setError(QString *error, const QString &message)
{
    if (error)
        *error = message;
}
} // namespace

QByteArray slipEncodeFrame(const QByteArray &payload)
{
    QByteArray out;
    out.reserve(payload.size() + 2);
    out.append(static_cast<char>(kSlipEnd));
    for (const char ch : payload) {
        const auto b = static_cast<quint8>(ch);
        if (b == kSlipEnd) {
            out.append(static_cast<char>(kSlipEsc));
            out.append(static_cast<char>(kSlipEscEnd));
        } else if (b == kSlipEsc) {
            out.append(static_cast<char>(kSlipEsc));
            out.append(static_cast<char>(kSlipEscEsc));
        } else {
            out.append(ch);
        }
    }
    out.append(static_cast<char>(kSlipEnd));
    return out;
}

bool slipExtractFrame(QByteArray &buffer, QByteArray *frame)
{
    // Find the closing delimiter: the second 0xC0 after the opening one.
    int start = -1;
    for (int i = 0; i < buffer.size(); ++i) {
        if (static_cast<quint8>(buffer[i]) == kSlipEnd) {
            start = i;
            break;
        }
    }
    if (start < 0) {
        buffer.clear(); // pure garbage; drop it
        return false;
    }
    for (int i = start + 1; i < buffer.size(); ++i) {
        if (static_cast<quint8>(buffer[i]) != kSlipEnd)
            continue;
        // Complete frame [start, i]: unescape the payload between delimiters.
        QByteArray out;
        out.reserve(i - start);
        for (int j = start + 1; j < i; ++j) {
            const auto b = static_cast<quint8>(buffer[j]);
            if (b == kSlipEsc && j + 1 < i) {
                const auto e = static_cast<quint8>(buffer[++j]);
                out.append(static_cast<char>(e == kSlipEscEnd ? kSlipEnd : kSlipEsc));
            } else {
                out.append(buffer[j]);
            }
        }
        buffer.remove(0, i + 1);
        if (frame)
            *frame = out;
        return true;
    }
    if (start > 0)
        buffer.remove(0, start); // keep from the opening delimiter on
    return false;
}

bool EspLoader::sendCommand(quint8 command, const QByteArray &payload, quint32 value, Response *response,
                            int timeoutMs, QString *error)
{
    QByteArray frame;
    frame.append(static_cast<char>(0x00)); // direction: request
    frame.append(static_cast<char>(command));
    frame.append(static_cast<char>(payload.size() & 0xFF));
    frame.append(static_cast<char>((payload.size() >> 8) & 0xFF));
    frame += le32(value);
    frame += payload;
    if (!m_transport.writeAll(slipEncodeFrame(frame))) {
        setError(error, QStringLiteral("Serial write failed."));
        return false;
    }
    return readResponse(response, timeoutMs, error);
}

bool EspLoader::readResponse(Response *response, int timeoutMs, QString *error)
{
    QByteArray frame;
    while (!slipExtractFrame(m_rxBuffer, &frame)) {
        const int before = m_rxBuffer.size();
        const int n = m_transport.readSome(m_rxBuffer, 4096, timeoutMs);
        if (n < 0) {
            setError(error, QStringLiteral("Serial read failed."));
            return false;
        }
        if (n == 0 && m_rxBuffer.size() == before) {
            setError(error, QStringLiteral("Timeout waiting for ESP loader response."));
            return false;
        }
    }
    if (frame.size() < 8) {
        setError(error, QStringLiteral("Short loader response (%1 bytes).").arg(frame.size()));
        return false;
    }
    if (static_cast<quint8>(frame[0]) != 0x01) {
        setError(error, QStringLiteral("Unexpected loader direction byte 0x%1.")
                            .arg(static_cast<quint8>(frame[0]), 2, 16, QChar(u'0')).toUpper());
        return false;
    }
    if (response) {
        response->command = static_cast<quint8>(frame[1]);
        const int size = static_cast<quint8>(frame[2]) | (static_cast<int>(static_cast<quint8>(frame[3])) << 8);
        response->value = readLe32(frame, 4);
        response->data = frame.mid(8, qMin(size, frame.size() - 8));
    }
    return true;
}

bool EspLoader::sync(QString *error, int attempts)
{
    QByteArray payload;
    payload.append(static_cast<char>(0x07));
    payload.append(static_cast<char>(0x07));
    payload.append(static_cast<char>(0x12));
    payload.append(static_cast<char>(0x20));
    payload.append(QByteArray(32, static_cast<char>(0x55)));

    QString lastError;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        Response response;
        if (sendCommand(kCmdSync, payload, 0, &response, 100, &lastError) && response.value == 0)
            return true;
    }
    setError(error, lastError.isEmpty() ? QStringLiteral("ESP sync failed.") : lastError);
    return false;
}

bool EspLoader::readReg(quint32 address, quint32 *value, QString *error)
{
    Response response;
    if (!sendCommand(kCmdReadReg, {}, address, &response, 1000, error))
        return false;
    if (value)
        *value = response.value;
    return true;
}

bool EspLoader::flashWrite(quint32 offset, const QByteArray &image,
                           const std::function<void(int)> &progress, QString *error)
{
    const int blocks = (image.size() + kFlashBlockSize - 1) / kFlashBlockSize;
    const quint32 blockSize = kFlashBlockSize;

    // FLASH_BEGIN: eraseSize covers the whole image (rounded up to a sector).
    {
        QByteArray payload;
        payload += le32(static_cast<quint32>(image.size()));
        payload += le32(static_cast<quint32>(blocks));
        payload += le32(blockSize);
        payload += le32(offset);
        // ESP8266 wants eraseSize as the last word when erasing; the ROM
        // treats (totalSize, numBlocks, blockSize, offset) uniformly.
        Response response;
        if (!sendCommand(kCmdFlashBegin, payload, 0, &response, 5000, error))
            return false;
        if (response.value != 0) {
            setError(error, QStringLiteral("FLASH_BEGIN failed (error 0x%1).").arg(response.value, 0, 16));
            return false;
        }
    }

    for (int seq = 0; seq < blocks; ++seq) {
        QByteArray block = image.mid(seq * kFlashBlockSize, kFlashBlockSize);
        block.resize(kFlashBlockSize, static_cast<char>(0xFF)); // pad tail block
        QByteArray payload;
        payload += le32(static_cast<quint32>(seq));
        payload += le32(0);
        payload += le32(0);
        payload += le32(static_cast<quint32>(block.size()));
        payload += block;
        Response response;
        if (!sendCommand(kCmdFlashData, payload, 0, &response, 3000, error))
            return false;
        if (response.value != 0) {
            setError(error, QStringLiteral("FLASH_DATA block %1 failed (error 0x%2).").arg(seq).arg(response.value, 0, 16));
            return false;
        }
        if (progress)
            progress(blocks ? (seq + 1) * 100 / blocks : 100);
    }

    // FLASH_END with value 0: reboot into the flashed image.
    {
        Response response;
        if (!sendCommand(kCmdFlashEnd, {}, 0, &response, 1000, error))
            return false;
        if (response.value != 0) {
            setError(error, QStringLiteral("FLASH_END failed (error 0x%1).").arg(response.value, 0, 16));
            return false;
        }
    }
    return true;
}

bool EspLoader::changeBaudrate(int baud, QString *error)
{
    Response response;
    if (!sendCommand(kCmdChangeBaudrate, {}, static_cast<quint32>(baud), &response, 1000, error))
        return false;
    return response.value == 0;
}

} // namespace ioview

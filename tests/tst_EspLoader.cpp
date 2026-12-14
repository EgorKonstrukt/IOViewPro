// SPDX-License-Identifier: MPL-2.0
// IOViewPro — EspLoader protocol tests (scripted transport, no hardware).
#include "core/EspLoader.h"

#include <QTest>

using namespace ioview;

namespace {

/// Records requests; auto-replies with a scripted value per command.
class FakeEspTransport : public EspTransport {
public:
    QByteArray written;                 ///< All request bytes (SLIP frames).
    QList<int> commands;                ///< Command opcodes in order.
    QMap<int, quint32> replyValues;     ///< cmd -> response value field.
    quint32 regValue = 0x164208;        ///< readReg canned reply.
    bool failWrites = false;

    bool writeAll(const QByteArray &data) override
    {
        if (failWrites)
            return false;
        written += data;
        QByteArray frame;
        QByteArray buffer = data;
        while (slipExtractFrame(buffer, &frame)) {
            if (frame.size() < 8)
                continue;
            const int cmd = static_cast<quint8>(frame[1]);
            commands.append(cmd);
            QByteArray reply;
            reply.append(static_cast<char>(0x01));
            reply.append(static_cast<char>(cmd));
            reply.append(static_cast<char>(0));
            reply.append(static_cast<char>(0));
            const quint32 v = (cmd == 0x0A) ? regValue : replyValues.value(cmd, 0);
            reply.append(static_cast<char>(v & 0xFF));
            reply.append(static_cast<char>((v >> 8) & 0xFF));
            reply.append(static_cast<char>((v >> 16) & 0xFF));
            reply.append(static_cast<char>((v >> 24) & 0xFF));
            pending_ += slipEncodeFrame(reply);
        }
        return true;
    }

    int readSome(QByteArray &out, int maxBytes, int /*timeoutMs*/) override
    {
        const int n = qMin(maxBytes, pending_.size());
        out.append(pending_.left(n));
        pending_.remove(0, n);
        return n;
    }

    void resetLog()
    {
        written.clear();
        commands.clear();
    }

private:
    QByteArray pending_;
};

QByteArray decodeFrame(const QByteArray &slip)
{
    QByteArray buffer = slip;
    QByteArray frame;
    slipExtractFrame(buffer, &frame);
    return frame;
}

} // namespace

class TestEspLoader : public QObject {
    Q_OBJECT
private slots:
    void slipRoundTrip();
    void syncSucceeds();
    void syncFailsAfterRetries();
    void readRegReturnsValue();
    void flashWriteSequence();
    void flashWriteErrorReported();
    void writeFailureReported();
};

void TestEspLoader::slipRoundTrip()
{
    QByteArray payload;
    payload.append('\xC0'); // delimiter must be escaped
    payload.append('\xDB'); // escape byte itself
    payload.append("plain");
    const QByteArray frame = slipEncodeFrame(payload);
    QVERIFY(static_cast<quint8>(frame[0]) == 0xC0);
    QVERIFY(static_cast<quint8>(frame[frame.size() - 1]) == 0xC0);
    QByteArray buffer = frame;
    QByteArray decoded;
    QVERIFY(slipExtractFrame(buffer, &decoded));
    QCOMPARE(decoded, payload);
    QVERIFY(buffer.isEmpty());
}

void TestEspLoader::syncSucceeds()
{
    FakeEspTransport transport;
    EspLoader loader(transport);
    QVERIFY(loader.sync());
    QCOMPARE(transport.commands, QList<int>{0x08});
    const QByteArray frame = decodeFrame(transport.written);
    QVERIFY(frame.size() >= 8 + 36);
    QCOMPARE(static_cast<quint8>(frame[1]), quint8(0x08));
}

void TestEspLoader::syncFailsAfterRetries()
{
    FakeEspTransport transport;
    transport.replyValues.insert(0x08, 0x06); // sync error value
    EspLoader loader(transport);
    QString error;
    QVERIFY(!loader.sync(&error, 3));
    QCOMPARE(transport.commands.size(), 3);
    QVERIFY(!error.isEmpty());
}

void TestEspLoader::readRegReturnsValue()
{
    FakeEspTransport transport;
    EspLoader loader(transport);
    quint32 value = 0;
    QVERIFY(loader.readReg(0x40001020, &value));
    QCOMPARE(value, quint32(0x164208));
}

void TestEspLoader::flashWriteSequence()
{
    FakeEspTransport transport;
    EspLoader loader(transport);
    const QByteArray image(2500, static_cast<char>(0xAB));
    QList<int> progress;
    QVERIFY(loader.flashWrite(0x1000, image, [&progress](int p) { progress.append(p); }));
    // BEGIN, 3x DATA (1024+1024+452), END
    QCOMPARE(transport.commands, (QList<int>{0x02, 0x03, 0x03, 0x03, 0x04}));
    QCOMPARE(progress, (QList<int>{33, 66, 100}));

    // The second DATA frame carries a full, unpadded block.
    QByteArray buffer = transport.written;
    QList<QByteArray> frames;
    QByteArray frame;
    while (slipExtractFrame(buffer, &frame))
        frames.append(frame);
    QCOMPARE(frames.size(), 5);
    const QByteArray &begin = frames[0];
    auto le = [](const QByteArray &b, int off) {
        return static_cast<quint32>(static_cast<quint8>(b[off]))
            | (static_cast<quint32>(static_cast<quint8>(b[off + 1])) << 8)
            | (static_cast<quint32>(static_cast<quint8>(b[off + 2])) << 16)
            | (static_cast<quint32>(static_cast<quint8>(b[off + 3])) << 24);
    };
    QCOMPARE(le(begin, 8), quint32(2500));  // erase size
    QCOMPARE(le(begin, 12), quint32(3));    // block count
    QCOMPARE(le(begin, 16), quint32(1024)); // block size
    QCOMPARE(le(begin, 20), quint32(0x1000)); // offset
    const QByteArray &data2 = frames[2];
    QCOMPARE(le(data2, 8), quint32(1));    // seq
    QCOMPARE(le(data2, 20), quint32(1024)); // len
    const QByteArray &data3 = frames[3];
    QCOMPARE(le(data3, 20), quint32(1024)); // tail block still full-size
    QVERIFY(static_cast<quint8>(data3[8 + 16 + 452]) == 0xFF); // padded with 0xFF
}

void TestEspLoader::flashWriteErrorReported()
{
    FakeEspTransport transport;
    transport.replyValues.insert(0x03, 0x06); // DATA refuses blocks
    EspLoader loader(transport);
    QString error;
    QVERIFY(!loader.flashWrite(0, QByteArray(10, 'x'), {}, &error));
    QVERIFY(error.contains(QStringLiteral("FLASH_DATA")));
}

void TestEspLoader::writeFailureReported()
{
    FakeEspTransport transport;
    transport.failWrites = true;
    EspLoader loader(transport);
    QString error;
    QVERIFY(!loader.sync(&error, 1));
    QVERIFY(!error.isEmpty());
}

QTEST_MAIN(TestEspLoader)
#include "tst_EspLoader.moc"

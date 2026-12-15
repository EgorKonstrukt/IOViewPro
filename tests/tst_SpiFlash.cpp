// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SpiFlashProgrammer tests (scripted MPSSE byte pipe).
#include "core/SpiFlash.h"

#include <QTest>

using namespace ioview;

namespace {

/// Records writes; serves read replies from a preloaded queue in order.
class FakeMpsseTransport : public EspTransport {
public:
    QByteArray written;
    QByteArray replies; ///< FIFO consumed by readSome().

    bool writeAll(const QByteArray &data) override
    {
        written += data;
        return true;
    }
    int readSome(QByteArray &out, int maxBytes, int /*timeoutMs*/) override
    {
        const int n = qMin(maxBytes, replies.size());
        out.append(replies.left(n));
        replies.remove(0, n);
        return n;
    }
};

bool containsBytes(const QByteArray &haystack, const QByteArray &needle)
{
    return haystack.contains(needle);
}

} // namespace

class TestSpiFlash : public QObject {
    Q_OBJECT
private slots:
    void initSyncEcho();
    void jedecIdRead();
    void writeImageCommandStream();
    void readFlashChunks();
};

void TestSpiFlash::initSyncEcho()
{
    FakeMpsseTransport transport;
    transport.replies = QByteArray("\xFA\xAA", 2);
    SpiFlashProgrammer prog(transport);
    QString error;
    QVERIFY(prog.init(1000000, &error));
    // 0xAA sync, 0x86 divisor (60M/1M-1 = 59), 0x80 pins CS high.
    QVERIFY(transport.written.startsWith(QByteArray("\xAA\x86\x3B\x00\x80\x08\x0D", 7)));
}

void TestSpiFlash::jedecIdRead()
{
    FakeMpsseTransport transport;
    transport.replies = QByteArray("\xFA\xAA", 2) + QByteArray("\xEF\x40\x17", 3);
    SpiFlashProgrammer prog(transport);
    QVERIFY(prog.init());
    QByteArray id;
    QVERIFY(prog.readJedecId(&id));
    QCOMPARE(id, QByteArray("\xEF\x40\x17", 3));
    // JEDEC command went out as an MPSSE posedge write of one byte (0x9F).
    QVERIFY(containsBytes(transport.written, QByteArray("\x10\x00\x00\x9F", 4)));
}

void TestSpiFlash::writeImageCommandStream()
{
    FakeMpsseTransport transport;
    transport.replies = QByteArray("\xFA\xAA", 2);
    // waitReady polls: WREN(1) + erase-wait(1) + per page WREN+PROG waits.
    // 300-byte image at 0: 1 sector erase, 2 pages -> 2 + 2*2 = 6 status reads.
    transport.replies += QByteArray(6, '\x00');
    SpiFlashProgrammer prog(transport);
    QVERIFY(prog.init());
    const QByteArray image(300, static_cast<char>(0x5A));
    QList<int> progress;
    QVERIFY(prog.writeImage(0, image, [&progress](int p) { progress.append(p); }));
    QCOMPARE(progress, (QList<int>{85, 100})); // 256/300 then complete
    // Sector erase command 0x20 + address 00 00 00 inside an MPSSE write.
    QVERIFY(containsBytes(transport.written, QByteArray("\x20\x00\x00\x00", 4)));
    // Page program commands (0x02) at offset 0 and 256 (256 + 44 byte pages).
    QVERIFY(containsBytes(transport.written, QByteArray("\x02\x00\x00\x00", 4)));
    QVERIFY(containsBytes(transport.written, QByteArray("\x02\x00\x01\x00", 4)));
}

void TestSpiFlash::readFlashChunks()
{
    FakeMpsseTransport transport;
    transport.replies = QByteArray("\xFA\xAA", 2) + QByteArray("ABCD") + QByteArray("EF");
    SpiFlashProgrammer prog(transport);
    QVERIFY(prog.init());
    QByteArray data;
    QVERIFY(prog.readFlash(0x1000, 6, &data));
    QCOMPARE(data, QByteArray("ABCDEF"));
}

QTEST_MAIN(TestSpiFlash)
#include "tst_SpiFlash.moc"

// SPDX-License-Identifier: MPL-2.0
// IOViewPro — TrafficBuffer bounds, snapshot and sequence semantics.
#include "core/TrafficBuffer.h"

#include <QTest>

#include <atomic>
#include <thread>

using namespace ioview;

class TestBuffer : public QObject {
    Q_OBJECT
private slots:
    void appendAndSnapshot();
    void enforcesMaxEntries();
    void enforcesMaxBytes();
    void clearResets();
    void overflowKeepsAbsoluteSequence();
    void clearKeepsMonotonicCounters();
    void snapshotFromClamps();
    void concurrentAppendAndSnapshot();
};

void TestBuffer::appendAndSnapshot()
{
    TrafficBuffer buf(100, 1024 * 1024);
    TrafficEntry a;
    a.payload = QByteArray("A");
    TrafficEntry b;
    b.payload = QByteArray("B");
    buf.append(a);
    buf.append(b);
    QCOMPARE(buf.size(), 2);
    const auto snap = buf.snapshot(1);
    QCOMPARE(snap.size(), 1);
    QCOMPARE(snap.first().payload, QByteArray("B"));
}

void TestBuffer::enforcesMaxEntries()
{
    TrafficBuffer buf(3, 1024 * 1024);
    for (int i = 0; i < 10; ++i) {
        TrafficEntry e;
        e.payload = QByteArray(1, static_cast<char>('0' + i));
        buf.append(e);
    }
    QCOMPARE(buf.size(), 3);
    QCOMPARE(buf.snapshot().first().payload, QByteArray(1, '7'));
}

void TestBuffer::enforcesMaxBytes()
{
    TrafficBuffer buf(1000, 10);
    TrafficEntry e;
    e.payload = QByteArray(6, 'x');
    buf.append(e);
    buf.append(e); // 12 bytes > 10: the oldest entry is dropped
    QCOMPARE(buf.size(), 1);
    QCOMPARE(buf.retainedBytes(), qint64(6));
    QCOMPARE(buf.droppedCount(), qint64(1));
}

void TestBuffer::clearResets()
{
    TrafficBuffer buf;
    TrafficEntry e;
    e.payload = QByteArray("x");
    buf.append(e);
    buf.clear();
    QCOMPARE(buf.size(), 0);
    QVERIFY(buf.snapshot().isEmpty());
}

void TestBuffer::overflowKeepsAbsoluteSequence()
{
    TrafficBuffer buf(3, 1024 * 1024);
    for (int i = 0; i < 10; ++i) {
        TrafficEntry e;
        e.payload = QByteArray::number(i);
        buf.append(e);
    }
    QCOMPARE(buf.appendedCount(), qint64(10));
    QCOMPARE(buf.droppedCount(), qint64(7));
    // A consumer that asks for sequence 0 gets the oldest retained entry and is
    // told where it really starts (7) instead of silently getting nothing.
    const auto fromZero = buf.snapshotFrom(0);
    QCOMPARE(fromZero.firstIndex, qint64(7));
    QCOMPARE(fromZero.entries.size(), 3);
    QCOMPARE(fromZero.entries.first().payload, QByteArray("7"));
    // Mid-range and end-of-range requests.
    const auto fromEight = buf.snapshotFrom(8);
    QCOMPARE(fromEight.firstIndex, qint64(8));
    QCOMPARE(fromEight.entries.size(), 2);
    QVERIFY(buf.snapshotFrom(10).entries.isEmpty());
}

void TestBuffer::clearKeepsMonotonicCounters()
{
    TrafficBuffer buf(10, 1024 * 1024);
    TrafficEntry e;
    e.payload = QByteArray("old");
    buf.append(e);
    buf.append(e);
    buf.clear();
    QCOMPARE(buf.appendedCount(), qint64(2));
    QCOMPARE(buf.droppedCount(), qint64(2));
    QVERIFY(buf.snapshotFrom(0).entries.isEmpty());
    // New entries after a clear must still be delivered to a consumer stuck at 0.
    TrafficEntry n;
    n.payload = QByteArray("new");
    buf.append(n);
    const auto snap = buf.snapshotFrom(0);
    QCOMPARE(snap.firstIndex, qint64(2));
    QCOMPARE(snap.entries.size(), 1);
    QCOMPARE(snap.entries.first().payload, QByteArray("new"));
}

void TestBuffer::snapshotFromClamps()
{
    TrafficBuffer buf(10, 1024 * 1024);
    TrafficEntry e;
    e.payload = QByteArray("x");
    buf.append(e);
    // Negative sequence numbers clamp to the first retained entry.
    const auto neg = buf.snapshotFrom(-5);
    QCOMPARE(neg.firstIndex, qint64(0));
    QCOMPARE(neg.entries.size(), 1);
    // maxCount limits the batch without changing firstIndex.
    const auto one = buf.snapshotFrom(0, 1);
    QCOMPARE(one.firstIndex, qint64(0));
    QCOMPARE(one.entries.size(), 1);
}

void TestBuffer::concurrentAppendAndSnapshot()
{
    constexpr int kTotal = 5000;
    TrafficBuffer buf(64, 1 << 20);
    std::atomic<bool> done{false};
    std::thread producer([&] {
        for (int i = 0; i < kTotal; ++i) {
            TrafficEntry e;
            e.payload = QByteArray::number(i);
            buf.append(e);
        }
        done.store(true);
    });
    int last = -1;
    int delivered = 0;
    bool ordered = true;
    qint64 seq = 0;
    while (true) {
        const auto snap = buf.snapshotFrom(seq);
        for (const TrafficEntry &e : snap.entries) {
            const int v = e.payload.toInt();
            if (v <= last)
                ordered = false; // duplicate or out-of-order delivery
            last = v;
            ++delivered;
        }
        seq = snap.firstIndex + snap.entries.size();
        if (done.load() && seq >= buf.appendedCount())
            break;
        std::this_thread::yield();
    }
    producer.join();
    QVERIFY(ordered);
    QVERIFY(delivered > 0);
    // The key anti-loss property: the newest entry is always delivered, even
    // when the ring overflowed between snapshots.
    QCOMPARE(last, kTotal - 1);
}

QTEST_MAIN(TestBuffer)
#include "tst_Buffer.moc"

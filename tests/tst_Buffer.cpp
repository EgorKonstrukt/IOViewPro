// SPDX-License-Identifier: MIT
// IOViewPro — TrafficBuffer bounds and snapshot semantics.
#include "core/TrafficBuffer.h"

#include <QTest>

using namespace ioview;

class TestBuffer : public QObject {
    Q_OBJECT
private slots:
    void appendAndSnapshot();
    void enforcesMaxEntries();
    void clearResets();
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

QTEST_MAIN(TestBuffer)
#include "tst_Buffer.moc"

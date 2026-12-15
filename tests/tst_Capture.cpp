// SPDX-License-Identifier: MPL-2.0
// IOViewPro — CaptureFile format, triggers, diff/rate analysis, replay.
#include "core/CaptureAnalysis.h"
#include "core/CaptureFile.h"
#include "core/CaptureTrigger.h"
#include "core/Session.h"

#include "FakePort.h"

#include <QTemporaryDir>
#include <QTest>

using namespace ioview;

namespace {
TrafficEntry entry(qint64 ms, Direction dir, const QByteArray &payload, const QString &source = QStringLiteral("COM3"))
{
    TrafficEntry e;
    e.timestamp = QDateTime::fromMSecsSinceEpoch(ms);
    e.direction = dir;
    e.payload = payload;
    e.source = source;
    return e;
}
} // namespace

class TestCapture : public QObject {
    Q_OBJECT
private slots:
    void binaryRoundTrip();
    void truncatedAndBadMagicRejected();
    void textExportFormats();
    void triggerSavesWindow();
    void triggerNoMatchNoFile();
    void diffFindsMismatch();
    void rateBucketsSum();
    void replaySendsPayloads();
    void sendsToLuaScriptShape();
};

void TestCapture::binaryRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("cap.iovcap"));
    const QVector<TrafficEntry> entries = {
        entry(1700000000000LL, Direction::Rx, QByteArray("\x00\xFF\x10", 3), QStringLiteral("COM3 — USB-SERIAL")),
        entry(1700000001000LL, Direction::Tx, QByteArray()),
        entry(1700000002500LL, Direction::Rx, QByteArray("hello"), QString()),
    };
    QVERIFY(writeCaptureFile(path, entries));
    QVector<TrafficEntry> back;
    QVERIFY(readCaptureFile(path, &back));
    QCOMPARE(back.size(), entries.size());
    for (int i = 0; i < entries.size(); ++i) {
        QCOMPARE(back[i].timestamp.toMSecsSinceEpoch(), entries[i].timestamp.toMSecsSinceEpoch());
        QCOMPARE(back[i].direction, entries[i].direction);
        QCOMPARE(back[i].payload, entries[i].payload);
        QCOMPARE(back[i].source, entries[i].source);
    }
}

void TestCapture::truncatedAndBadMagicRejected()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("cap.iovcap"));
    QVERIFY(writeCaptureFile(path, {entry(1000, Direction::Rx, QByteArray("abcdef"))}));

    QFile file(path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QByteArray bytes = file.readAll();
    file.close();
    bytes.truncate(bytes.size() - 3); // chop inside the payload
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(bytes);
    file.close();

    QVector<TrafficEntry> out;
    QString error;
    QVERIFY(!readCaptureFile(path, &out, &error));
    QVERIFY(error.contains(QStringLiteral("Truncated")));

    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QByteArray("NOPE!!xxxx"));
    file.close();
    QVERIFY(!readCaptureFile(path, &out, &error));
    QVERIFY(error.contains(QStringLiteral("magic")));
}

void TestCapture::textExportFormats()
{
    const QVector<TrafficEntry> entries = {entry(1700000000000LL, Direction::Rx, QByteArray("Hi"), QStringLiteral("COM3"))};
    const QString csv = captureToCsv(entries);
    QVERIFY(csv.startsWith(QStringLiteral("timestamp,direction,source,hex,text\n")));
    QVERIFY(csv.contains(QStringLiteral(",R,COM3,48 69,Hi")));
    const QString tsv = captureToTsv(entries);
    QVERIFY(tsv.startsWith(QStringLiteral("# IOViewPro session log\n")));
    QVERIFY(tsv.contains(QStringLiteral("\tR\tCOM3\t48 69\n")));
}

void TestCapture::triggerSavesWindow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    CaptureTriggerRule rule;
    rule.pattern = QStringLiteral("boom");
    rule.preEntries = 2;
    rule.postEntries = 1;
    rule.outputPath = dir.filePath(QStringLiteral("hit-%d.iovcap"));

    CaptureTriggerEngine engine;
    engine.setRules({rule});
    QString savedPath;
    engine.setCallback([&savedPath](const QString &path, const QString &) { savedPath = path; });

    engine.feed(entry(1000, Direction::Rx, QByteArray("one")));
    engine.feed(entry(1100, Direction::Rx, QByteArray("two")));
    engine.feed(entry(1200, Direction::Rx, QByteArray("boom now")));
    QVERIFY(savedPath.isEmpty()); // post window not complete yet
    engine.feed(entry(1300, Direction::Rx, QByteArray("after")));
    QVERIFY(!savedPath.isEmpty());
    QCOMPARE(engine.triggerCount(), 1);

    QVector<TrafficEntry> saved;
    QVERIFY(readCaptureFile(savedPath, &saved));
    QCOMPARE(saved.size(), 4); // two pre + match + one post
    QCOMPARE(saved[0].payload, QByteArray("one"));
    QCOMPARE(saved[2].payload, QByteArray("boom now"));
    QCOMPARE(saved[3].payload, QByteArray("after"));
}

void TestCapture::triggerNoMatchNoFile()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    CaptureTriggerRule rule;
    rule.pattern = QStringLiteral("never-seen");
    rule.outputPath = dir.filePath(QStringLiteral("hit.iovcap"));
    CaptureTriggerEngine engine;
    engine.setRules({rule});
    engine.feed(entry(1000, Direction::Rx, QByteArray("quiet traffic")));
    engine.feed(entry(1100, Direction::Tx, QByteArray("never-seen in TX"))); // wrong direction
    QCOMPARE(engine.triggerCount(), 0);
    QVERIFY(!QFileInfo::exists(rule.outputPath));
}

void TestCapture::diffFindsMismatch()
{
    const QVector<TrafficEntry> a = {entry(0, Direction::Rx, QByteArray("abc")),
                                     entry(1, Direction::Rx, QByteArray("defg")),
                                     entry(2, Direction::Tx, QByteArray("tail"))};
    const QVector<TrafficEntry> same = a;
    QVERIFY(diffCaptures(a, same).equal);

    QVector<TrafficEntry> b = a;
    b[1].payload = QByteArray("dexx"); // differs at byte 2
    const CaptureDiff d = diffCaptures(a, b);
    QVERIFY(!d.equal);
    QCOMPARE(d.commonPrefix, 1);
    QCOMPARE(d.firstMismatch, 1);
    QCOMPARE(d.firstDifferingByte, 2);

    const CaptureDiff shorty = diffCaptures(a, a.mid(0, 2));
    QCOMPARE(shorty.commonPrefix, 2);
    QCOMPARE(shorty.entriesOnlyInA, 1);
    QCOMPARE(shorty.entriesOnlyInB, 0);
    QCOMPARE(shorty.firstMismatch, -1);
}

void TestCapture::rateBucketsSum()
{
    const QVector<TrafficEntry> entries = {
        entry(10000, Direction::Rx, QByteArray(100, 'a')),
        entry(10400, Direction::Tx, QByteArray(50, 'b')),
        entry(11250, Direction::Rx, QByteArray(25, 'c')),
    };
    const QVector<RateBucket> buckets = trafficRate(entries, 1000);
    QCOMPARE(buckets.size(), 2);
    QCOMPARE(buckets[0].rxBytes, qint64(100));
    QCOMPARE(buckets[0].txBytes, qint64(50));
    QCOMPARE(buckets[0].rxEntries, 1);
    QCOMPARE(buckets[1].rxBytes, qint64(25));
    QVERIFY(trafficRate({}).isEmpty());
}

void TestCapture::replaySendsPayloads()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    const QVector<TrafficEntry> entries = {entry(0, Direction::Rx, QByteArray("AA")),
                                           entry(1, Direction::Tx, QByteArray("BB")),
                                           entry(2, Direction::Rx, QByteArray("CC"))};
    QVERIFY(session.replayEntries(entries, 10));
    QElapsedTimer timer;
    timer.start();
    while (session.isReplaying() && timer.elapsed() < 5000)
        QCoreApplication::processEvents();
    QVERIFY(!session.isReplaying());
    QCOMPARE(port->written, QByteArray("AABBCC"));
}

void TestCapture::sendsToLuaScriptShape()
{
    const QVector<TrafficEntry> entries = {entry(1000, Direction::Rx, QByteArray("ignored")),
                                           entry(2000, Direction::Tx, QByteArray("AT")),
                                           entry(2600, Direction::Tx, QByteArray("\x01\x02", 2))};
    const QString script = sendsToLuaScript(entries);
    QVERIFY(script.contains(QStringLiteral("ioview.after(0, function() ioview.sendHex(\"41 54\") end)")));
    QVERIFY(script.contains(QStringLiteral("ioview.after(600, function() ioview.sendHex(\"01 02\") end)")));
    QVERIFY(!script.contains(QStringLiteral("ignored")));
}

QTEST_MAIN(TestCapture)
#include "tst_Capture.moc"

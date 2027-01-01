// SPDX-License-Identifier: MPL-2.0
// IOViewPro — Session behaviour against a fake transport.
#include "core/Session.h"

#include "FakePort.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ioview;

namespace {

/// Backend that reports a failed write synchronously via errorOccurred().
class ErrorReportingFakePort : public FakePort {
public:
    qint64 write(const QByteArray &) override
    {
        if (!m_open)
            return -1;
        emit errorOccurred(QStringLiteral("write failed"));
        return -1;
    }
};

/// Backend that fails a write without emitting errorOccurred().
class SilentFailureFakePort : public FakePort {
public:
    qint64 write(const QByteArray &) override { return -1; }
};

/// Backend that reports a partial write together with a synchronous error.
class PartialErrorFakePort : public FakePort {
public:
    qint64 write(const QByteArray &) override
    {
        if (!m_open)
            return -1;
        emit errorOccurred(QStringLiteral("partial write failed"));
        return 2;
    }
};

} // namespace

class TestSession : public QObject {
    Q_OBJECT
private slots:
    void batchesReceivedBytes();
    void sendIsBufferedAndCounted();
    void sendFailsWhenClosed();
    void closeFlushesTrailingBytes();
    void clearKeepsNewTrafficFlowing();
    void autoReconnectsAfterUnexpectedClose();
    void manualDisconnectCancelsReconnect();
    void saveCaptureFormats();
    void failedWriteCountsOneError();
    void silentWriteFailureCountsOnce();
    void partialWriteWithErrorRecordsSentPrefix();
};

void TestSession::batchesReceivedBytes()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVector<QVector<TrafficEntry>> batches;
    connect(&session, &Session::entriesReady, this,
            [&batches](const QVector<TrafficEntry> &b) { batches.push_back(b); });
    QVERIFY(session.connectPort());
    port->feed(QByteArray("abc"));
    QTRY_VERIFY(!batches.isEmpty());
    QCOMPARE(batches.first().size(), 1);
    QCOMPARE(batches.first().first().payload, QByteArray("abc"));
    QCOMPARE(batches.first().first().direction, Direction::Rx);
    QCOMPARE(session.rxBytes(), qint64(3));
    QCOMPARE(session.rxPackets(), qint64(1));
}

void TestSession::sendIsBufferedAndCounted()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    QVERIFY(session.send(QByteArray("xy")));
    QCOMPARE(port->written, QByteArray("xy"));
    QCOMPARE(session.txBytes(), qint64(2));
    QCOMPARE(session.txPackets(), qint64(1));
    // TX traffic is captured in the ring buffer like RX traffic.
    const auto snap = session.buffer().snapshotFrom(0);
    QCOMPARE(snap.entries.size(), 1);
    QCOMPARE(snap.entries.first().direction, Direction::Tx);
    QCOMPARE(snap.entries.first().payload, QByteArray("xy"));
}

void TestSession::sendFailsWhenClosed()
{
    Session session;
    session.setPort(new FakePort);
    QVERIFY(!session.send(QByteArray("x"))); // port never opened
    QCOMPARE(session.txBytes(), qint64(0));
}

void TestSession::closeFlushesTrailingBytes()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVector<QVector<TrafficEntry>> batches;
    connect(&session, &Session::entriesReady, this,
            [&batches](const QVector<TrafficEntry> &b) { batches.push_back(b); });
    QVector<bool> connectionEvents;
    connect(&session, &Session::connectionChanged, this,
            [&connectionEvents](bool open) { connectionEvents.push_back(open); });
    QVERIFY(session.connectPort());
    port->feed(QByteArray("tail"));
    port->close(); // must flush the pending batch before announcing the close
    QTRY_VERIFY(!batches.isEmpty());
    QCOMPARE(batches.first().first().payload, QByteArray("tail"));
    QCOMPARE(connectionEvents, (QVector<bool>{true, false}));
}

void TestSession::clearKeepsNewTrafficFlowing()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVector<QByteArray> payloads;
    connect(&session, &Session::entriesReady, this, [&payloads](const QVector<TrafficEntry> &b) {
        for (const TrafficEntry &e : b)
            payloads.push_back(e.payload);
    });
    QVERIFY(session.connectPort());
    port->feed(QByteArray("one"));
    QTRY_COMPARE(payloads.size(), 1);
    session.clear();
    port->feed(QByteArray("two"));
    QTRY_COMPARE(payloads.size(), 2);
    QCOMPARE(payloads.at(0), QByteArray("one"));
    QCOMPARE(payloads.at(1), QByteArray("two"));
}

void TestSession::autoReconnectsAfterUnexpectedClose()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    session.setAutoReconnect(true);
    QVector<bool> events;
    connect(&session, &Session::connectionChanged, this, [&events](bool open) { events.push_back(open); });
    QVERIFY(session.connectPort());
    port->close(); // cable yank, not a user disconnect
    QVERIFY(!session.isOpen());
    QTRY_VERIFY_WITH_TIMEOUT(session.isOpen(), 3000); // first back-off is 1 s
    QCOMPARE(events, (QVector<bool>{true, false, true}));
    session.disconnectPort();
}

void TestSession::manualDisconnectCancelsReconnect()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    session.setAutoReconnect(true);
    QVERIFY(session.connectPort());
    port->close();
    session.disconnectPort(); // user says stop
    QTest::qWait(1500);        // longer than the first back-off
    QVERIFY(!session.isOpen());
}

void TestSession::saveCaptureFormats()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    port->feed(QByteArray("AB"));
    QVERIFY(session.send(QByteArray("xy")));
    session.disconnectPort();

    const QString csvPath = dir.filePath(QStringLiteral("cap.csv"));
    QString error;
    QVERIFY2(session.saveCaptureCsv(csvPath, &error), qPrintable(error));
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::ReadOnly));
    const QString csvText = QString::fromUtf8(csv.readAll());
    QVERIFY(csvText.startsWith(QStringLiteral("timestamp,direction,source,hex,text\n")));
    QVERIFY(csvText.contains(QStringLiteral(",R,FAKE,41 42,AB")));
    QVERIFY(csvText.contains(QStringLiteral(",T,FAKE,78 79,xy")));

    const QString tsvPath = dir.filePath(QStringLiteral("cap.tsv"));
    QVERIFY2(session.saveCaptureTsv(tsvPath, &error), qPrintable(error));
    QFile tsv(tsvPath);
    QVERIFY(tsv.open(QIODevice::ReadOnly));
    const QString tsvText = QString::fromUtf8(tsv.readAll());
    QVERIFY(tsvText.contains(QStringLiteral("# IOViewPro session log")));
    QVERIFY(tsvText.contains(QStringLiteral("\tR\tFAKE\t41 42")));
    QVERIFY(tsvText.contains(QStringLiteral("\tT\tFAKE\t78 79")));
}

void TestSession::failedWriteCountsOneError()
{
    Session session;
    auto *port = new ErrorReportingFakePort;
    session.setPort(port);
    QVector<QString> statuses;
    connect(&session, &Session::statusMessage, this,
            [&statuses](const QString &message) { statuses.push_back(message); });
    QVERIFY(session.connectPort());
    QVERIFY(!session.send(QByteArray("x")));
    QCOMPARE(session.errors(), qint64(1));
    QCOMPARE(session.txBytes(), qint64(0));
    QVERIFY(session.buffer().size() == 0);
    QVERIFY(statuses.contains(QStringLiteral("write failed")));
}

void TestSession::silentWriteFailureCountsOnce()
{
    Session session;
    session.setPort(new SilentFailureFakePort);
    QVERIFY(session.connectPort());
    QVERIFY(!session.send(QByteArray("x")));
    QCOMPARE(session.errors(), qint64(1));
}

void TestSession::partialWriteWithErrorRecordsSentPrefix()
{
    Session session;
    session.setPort(new PartialErrorFakePort);
    QVector<QString> statuses;
    connect(&session, &Session::statusMessage, this,
            [&statuses](const QString &message) { statuses.push_back(message); });
    QVERIFY(session.connectPort());
    QVERIFY(session.send(QByteArray("abcd")));
    QCOMPARE(session.errors(), qint64(1));
    QCOMPARE(session.txBytes(), qint64(2));
    QCOMPARE(session.txPackets(), qint64(1));
    const auto snap = session.buffer().snapshotFrom(0);
    QCOMPARE(snap.entries.size(), 1);
    QCOMPARE(snap.entries.first().direction, Direction::Tx);
    QCOMPARE(snap.entries.first().payload, QByteArray("ab"));
    QVERIFY(statuses.contains(QStringLiteral("partial write failed")));
}

QTEST_MAIN(TestSession)
#include "tst_Session.moc"

// SPDX-License-Identifier: MPL-2.0
// IOViewPro — loopback integration tests for the QtNetwork backends.
#include "core/Session.h"
#include "io/TcpClientBackend.h"
#include "io/TcpServerBackend.h"
#include "io/UdpBackend.h"

#include <QRandomGenerator>
#include <QScopedPointer>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTest>
#include <QUdpSocket>

using namespace ioview;

class TestNetwork : public QObject {
    Q_OBJECT
private:
    static quint16 freeTcpPort()
    {
        QTcpServer probe;
        if (!probe.listen(QHostAddress::LocalHost, 0))
            return 0;
        const quint16 port = probe.serverPort();
        probe.close();
        return port;
    }
    static quint16 freeUdpPort()
    {
        // No bind probe for UDP (SO_REUSE makes it ambiguous); pick a high
        // random port and let the test skip if it is busy.
        return static_cast<quint16>(47100 + QRandomGenerator::global()->bounded(1000));
    }

private slots:
    void udpRoundTrip_data();
    void udpRoundTrip();
    void tcpClientServerRoundTrip();
    void tcpClientConnectFailure();
    void tcpServerRejectsBeyondMaxClients();
    void udpEmptyRemoteHostFails();
    void udpHostnameOpensAfterResolution();
    void udpCloseDuringLookupCancels();
    void tcpServerWriteWithoutClientsReportsError();
};

void TestNetwork::udpRoundTrip_data()
{
    QTest::addColumn<QString>("remoteHost");
    QTest::newRow("ip literal") << QStringLiteral("127.0.0.1");
    QTest::newRow("host name") << QStringLiteral("localhost");
}

void TestNetwork::udpRoundTrip()
{
    QFETCH(QString, remoteHost);
    const quint16 portA = freeUdpPort();
    const quint16 portB = static_cast<quint16>(portA + 1);

    UdpSettings sa;
    sa.localPort = portA;
    sa.remoteHost = remoteHost;
    sa.remotePort = portB;
    UdpSettings sb;
    sb.localPort = portB;
    sb.remoteHost = remoteHost;
    sb.remotePort = portA;

    UdpBackend a(sa);
    UdpBackend b(sb);
    if (!a.open() || !b.open())
        QSKIP("UDP ports busy on this machine.");
    QByteArray received;
    QString source;
    connect(&a, &AbstractPort::bytesReceived, this,
            [&](const QByteArray &data, const QString &src) { received = data; source = src; });

    // Host names resolve asynchronously: wait for both sides to be open.
    QTRY_VERIFY_WITH_TIMEOUT(a.isOpen() && b.isOpen(), 3000);
    QVERIFY(b.write(QByteArray("ping")) >= 0);
    QTRY_COMPARE_WITH_TIMEOUT(received, QByteArray("ping"), 3000);
    QVERIFY(!source.isEmpty()); // sender endpoint is reported

    a.close();
    b.close();
    QVERIFY(!a.isOpen());
}

void TestNetwork::tcpClientServerRoundTrip()
{
    const quint16 port = freeTcpPort();
    QVERIFY(port != 0);

    TcpServerSettings ts;
    ts.listenPort = port;
    ts.maxClients = 4;
    TcpServerBackend server(ts);
    QVERIFY(server.open());

    TcpClientSettings tc;
    tc.host = QStringLiteral("127.0.0.1");
    tc.port = port;
    tc.timeoutMs = 2000;
    TcpClientBackend client(tc);
    QSignalSpy opened(&client, &AbstractPort::opened);
    QSignalSpy closedSpy(&client, &AbstractPort::closed);
    QVERIFY(client.open()); // returns immediately; opened() follows asynchronously
    QTRY_COMPARE_WITH_TIMEOUT(opened.count(), 1, 3000);
    QVERIFY(client.isOpen());

    // client -> server
    QByteArray fromServer;
    connect(&server, &AbstractPort::bytesReceived, this,
            [&](const QByteArray &data, const QString &) { fromServer = data; });
    QVERIFY(client.write(QByteArray("hello")) >= 0);
    QTRY_COMPARE_WITH_TIMEOUT(fromServer, QByteArray("hello"), 3000);

    // server -> all connected clients
    QByteArray fromClient;
    connect(&client, &AbstractPort::bytesReceived, this,
            [&](const QByteArray &data, const QString &) { fromClient = data; });
    QTRY_VERIFY_WITH_TIMEOUT(server.extraStatus().contains(QChar(u'1')), 3000);
    QVERIFY(server.write(QByteArray("world")) >= 0);
    QTRY_COMPARE_WITH_TIMEOUT(fromClient, QByteArray("world"), 3000);

    client.close();
    // Exactly one closed() for one opened() (the old code emitted it twice).
    QCOMPARE(closedSpy.count(), 1);
    server.close();
    QVERIFY(!server.isOpen());
}

void TestNetwork::tcpClientConnectFailure()
{
    const quint16 port = freeTcpPort(); // probed, then closed: nothing listens
    QVERIFY(port != 0);
    TcpClientSettings tc;
    tc.host = QStringLiteral("127.0.0.1");
    tc.port = port;
    tc.timeoutMs = 1500;
    TcpClientBackend client(tc);
    QSignalSpy opened(&client, &AbstractPort::opened);
    QSignalSpy errors(&client, &AbstractPort::errorOccurred);
    QVERIFY(client.open());
    QTRY_VERIFY_WITH_TIMEOUT(errors.count() >= 1, 3000);
    QCOMPARE(opened.count(), 0);
    QVERIFY(!client.isOpen());
}

void TestNetwork::tcpServerRejectsBeyondMaxClients()
{
    const quint16 port = freeTcpPort();
    QVERIFY(port != 0);
    TcpServerSettings ts;
    ts.listenPort = port;
    ts.maxClients = 1;
    TcpServerBackend server(ts);
    QVERIFY(server.open());

    auto connectClient = [&]() {
        TcpClientSettings tc;
        tc.host = QStringLiteral("127.0.0.1");
        tc.port = port;
        tc.timeoutMs = 2000;
        return new TcpClientBackend(tc);
    };
    QScopedPointer<TcpClientBackend> first(connectClient());
    QSignalSpy firstOpened(first.data(), &AbstractPort::opened);
    QVERIFY(first->open());
    QTRY_COMPARE_WITH_TIMEOUT(firstOpened.count(), 1, 3000);

    QSignalSpy serverErrors(&server, &AbstractPort::errorOccurred);
    QScopedPointer<TcpClientBackend> second(connectClient());
    QVERIFY(second->open());
    // The server accepts at TCP level then must reject with a clear error.
    QTRY_VERIFY_WITH_TIMEOUT(serverErrors.count() >= 1, 3000);
    QVERIFY(serverErrors.last().at(0).toString().contains(QStringLiteral("limit")));
    QVERIFY(server.extraStatus().contains(QChar(u'1'))); // still exactly one client

    first->close();
    server.close();
}

void TestNetwork::udpEmptyRemoteHostFails()
{
    const quint16 port = freeUdpPort();
    UdpSettings s;
    s.localPort = port;
    s.remoteHost = QString();
    UdpBackend b(s);
    QSignalSpy opened(&b, &AbstractPort::opened);
    QSignalSpy errors(&b, &AbstractPort::errorOccurred);
    QVERIFY(!b.open());
    QCOMPARE(opened.count(), 0);
    QCOMPARE(errors.count(), 1);
    QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("empty"), Qt::CaseInsensitive));
    QVERIFY(!b.isOpen());
}

void TestNetwork::udpHostnameOpensAfterResolution()
{
    const quint16 port = freeUdpPort();
    UdpSettings s;
    s.localPort = port;
    s.remoteHost = QStringLiteral("localhost");
    UdpBackend b(s);
    QSignalSpy opened(&b, &AbstractPort::opened);
    if (!b.open())
        QSKIP("UDP port busy on this machine.");
    QCOMPARE(opened.count(), 0);      // must not open before resolution
    QVERIFY(!b.isOpen());
    QCOMPARE(b.write(QByteArray("x")), qint64(-1));
    QVERIFY(b.open());                // second open while pending is a no-op
    QTRY_COMPARE_WITH_TIMEOUT(opened.count(), 1, 3000);
    QVERIFY(b.isOpen());
    b.close();
    QVERIFY(!b.isOpen());
}

void TestNetwork::udpCloseDuringLookupCancels()
{
    const quint16 port = freeUdpPort();
    UdpSettings s;
    s.localPort = port;
    s.remoteHost = QStringLiteral("localhost");
    UdpBackend b(s);
    QSignalSpy opened(&b, &AbstractPort::opened);
    QSignalSpy closed(&b, &AbstractPort::closed);
    QSignalSpy errors(&b, &AbstractPort::errorOccurred);
    if (!b.open())
        QSKIP("UDP port busy on this machine.");
    b.close();
    QVERIFY(!b.isOpen());
    QTest::qWait(150); // let any already-queued lookup callback run
    QCOMPARE(opened.count(), 0);
    QCOMPARE(closed.count(), 0);
    QCOMPARE(errors.count(), 0);
    // bound port was released
    QUdpSocket probe;
    QVERIFY(probe.bind(QHostAddress::Any, port, QUdpSocket::ShareAddress));
    probe.close();
    // reopen works and emits exactly one opened()
    QVERIFY(b.open());
    QTRY_COMPARE_WITH_TIMEOUT(opened.count(), 1, 3000);
    QVERIFY(b.isOpen());
    b.close();
}

void TestNetwork::tcpServerWriteWithoutClientsReportsError()
{
    const quint16 port = freeTcpPort();
    QVERIFY(port != 0);
    TcpServerSettings ts;
    ts.listenPort = port;
    ts.maxClients = 2;
    Session session;
    auto *server = new TcpServerBackend(ts);
    session.setPort(server);
    QVector<QString> statuses;
    connect(&session, &Session::statusMessage, this,
            [&statuses](const QString &message) { statuses.push_back(message); });
    QVERIFY(session.connectPort());
    QVERIFY(session.isOpen());
    QVERIFY(!session.send(QByteArray("x")));
    QCOMPARE(session.errors(), qint64(1));
    QCOMPARE(session.txBytes(), qint64(0));
    QVERIFY(!statuses.isEmpty());
    QVERIFY(statuses.last().contains(QStringLiteral("No clients"), Qt::CaseInsensitive));
    session.disconnectPort();
}

QTEST_MAIN(TestNetwork)
#include "tst_network.moc"

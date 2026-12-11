// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP server protocol and tool tests.
#include "core/McpServer.h"
#include "core/Session.h"

#include "FakePort.h"

#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

using namespace ioview;

namespace {

QJsonObject request(int id, const QString &method, const QJsonObject &params = {})
{
    QJsonObject obj;
    obj.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    obj.insert(QStringLiteral("id"), id);
    obj.insert(QStringLiteral("method"), method);
    if (!params.isEmpty())
        obj.insert(QStringLiteral("params"), params);
    return obj;
}

QJsonObject toolCall(int id, const QString &name, const QJsonObject &args = {})
{
    QJsonObject params;
    params.insert(QStringLiteral("name"), name);
    params.insert(QStringLiteral("arguments"), args);
    return request(id, QStringLiteral("tools/call"), params);
}

QJsonObject structuredOf(const QJsonObject &response)
{
    return response.value(QStringLiteral("result")).toObject().value(QStringLiteral("structuredContent")).toObject();
}

bool readHttpResponse(QTcpSocket &socket, QJsonObject *out, int timeoutMs = 3000)
{
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&socket, &QTcpSocket::disconnected, &loop, &QEventLoop::quit);
    timer.start(timeoutMs);
    loop.exec();
    const QByteArray all = socket.readAll();
    const int split = all.indexOf("\r\n\r\n");
    if (split < 0) {
        qWarning() << "no complete HTTP response, raw:" << all;
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(all.mid(split + 4));
    if (!doc.isObject()) {
        qWarning() << "HTTP body is not a JSON object, raw:" << all;
        return false;
    }
    *out = doc.object();
    return true;
}

void sendHttp(QTcpSocket &socket, const QJsonObject &payload)
{
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const QString head = QStringLiteral("POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: %1\r\nConnection: close\r\n\r\n")
                             .arg(body.size());
    socket.write(head.toUtf8() + body);
}

} // namespace

class TestMcp : public QObject {
    Q_OBJECT
private slots:
    void initializeAndPing();
    void toolsListContainsCoreTools();
    void statusSendAndReadRecent();
    void unknownToolIsError();
    void notificationHasNoResponse();
    void httpRoundTrip();
    void lineTransport();
    void searchCapture();
    void waitForPattern();
    void saveCaptureTool();
    void serialLineToolsRequireSerialPort();
    void controllerTools();
};

void TestMcp::initializeAndPing()
{
    Session session;
    McpServer server(&session);
    QJsonObject initParams;
    initParams.insert(QStringLiteral("protocolVersion"), QStringLiteral("2025-03-26"));
    const QJsonObject init = server.handleRequest(request(1, QStringLiteral("initialize"), initParams));
    const QJsonObject result = init.value(QStringLiteral("result")).toObject();
    QCOMPARE(result.value(QStringLiteral("protocolVersion")).toString(), QStringLiteral("2025-03-26"));
    QCOMPARE(result.value(QStringLiteral("serverInfo")).toObject().value(QStringLiteral("name")).toString(),
             QStringLiteral("IOViewPro"));

    const QJsonObject ping = server.handleRequest(request(2, QStringLiteral("ping")));
    QVERIFY(ping.contains(QStringLiteral("result")));
    QVERIFY(!ping.contains(QStringLiteral("error")));
}

void TestMcp::toolsListContainsCoreTools()
{
    Session session;
    McpServer server(&session);
    const QJsonObject response = server.handleRequest(request(1, QStringLiteral("tools/list")));
    const QJsonArray tools = response.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    QStringList names;
    for (const QJsonValue &tool : tools)
        names.append(tool.toObject().value(QStringLiteral("name")).toString());
    for (const QString &expected : {QStringLiteral("get_status"), QStringLiteral("list_serial_ports"),
                                    QStringLiteral("connect_serial"), QStringLiteral("connect_tcp_client"),
                                    QStringLiteral("send_text"), QStringLiteral("send_hex"),
                                    QStringLiteral("read_recent"), QStringLiteral("disconnect")})
        QVERIFY2(names.contains(expected), qPrintable(expected));
}

void TestMcp::statusSendAndReadRecent()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    McpServer server(&session);

    const QJsonObject status = structuredOf(server.handleRequest(toolCall(1, QStringLiteral("get_status"))));
    QVERIFY(status.value(QStringLiteral("connected")).toBool());
    QCOMPARE(status.value(QStringLiteral("version")).toString(), QStringLiteral(IOVIEW_VERSION));
    QCOMPARE(status.value(QStringLiteral("displayName")).toString(), QStringLiteral("FAKE"));

    QJsonObject sendArgs;
    sendArgs.insert(QStringLiteral("text"), QStringLiteral("hi\\r\\n"));
    const QJsonObject sent = structuredOf(server.handleRequest(toolCall(2, QStringLiteral("send_text"), sendArgs)));
    QCOMPARE(sent.value(QStringLiteral("sentBytes")).toInt(), 4);
    QCOMPARE(port->written, QByteArray("hi\r\n"));

    QJsonObject hexArgs;
    hexArgs.insert(QStringLiteral("hex"), QStringLiteral("0x41 42"));
    const QJsonObject sentHex = structuredOf(server.handleRequest(toolCall(3, QStringLiteral("send_hex"), hexArgs)));
    QCOMPARE(sentHex.value(QStringLiteral("sentBytes")).toInt(), 2);

    const QJsonObject recent = structuredOf(server.handleRequest(toolCall(4, QStringLiteral("read_recent"))));
    QCOMPARE(recent.value(QStringLiteral("count")).toInt(), 2);
    const QJsonArray entries = recent.value(QStringLiteral("entries")).toArray();
    const QJsonObject reset = structuredOf(server.handleRequest(toolCall(5, QStringLiteral("reset_stats"))));
    QVERIFY(reset.value(QStringLiteral("reset")).toBool());
    QCOMPARE(reset.value(QStringLiteral("stats")).toObject().value(QStringLiteral("txBytes")).toInt(), 0);
    QCOMPARE(session.txBytes(), qint64(0));

    QCOMPARE(entries.at(1).toObject().value(QStringLiteral("direction")).toString(), QStringLiteral("tx"));
    QCOMPARE(entries.at(1).toObject().value(QStringLiteral("hex")).toString(), QStringLiteral("41 42"));
}

void TestMcp::unknownToolIsError()
{
    Session session;
    McpServer server(&session);
    const QJsonObject response = server.handleRequest(toolCall(9, QStringLiteral("no_such_tool")));
    QCOMPARE(response.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt(), -32602);
}

void TestMcp::notificationHasNoResponse()
{
    Session session;
    McpServer server(&session);
    QJsonObject notification;
    notification.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    notification.insert(QStringLiteral("method"), QStringLiteral("notifications/initialized"));
    QVERIFY(server.handleRequest(notification).isEmpty());
}

void TestMcp::httpRoundTrip()
{
    Session session;
    McpServer server(&session);
    QString error;
    QVERIFY2(server.start(0, &error), qPrintable(error));
    QVERIFY(server.port() != 0);

    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, server.port());
    QVERIFY(socket.waitForConnected(2000));
    sendHttp(socket, request(7, QStringLiteral("ping")));
    QJsonObject response;
    QVERIFY(readHttpResponse(socket, &response));
    QCOMPARE(response.value(QStringLiteral("id")).toInt(), 7);
    QVERIFY(response.contains(QStringLiteral("result")));

    server.stop();
    QVERIFY(!server.isListening());
}

void TestMcp::lineTransport()
{
    Session session;
    McpServer server(&session);

    const QString ping = server.handleLine(QStringLiteral(R"({"jsonrpc":"2.0","id":5,"method":"ping"})"));
    const QJsonObject pingObj = QJsonDocument::fromJson(ping.toUtf8()).object();
    QCOMPARE(pingObj.value(QStringLiteral("id")).toInt(), 5);
    QVERIFY(pingObj.contains(QStringLiteral("result")));

    // Notifications and blank lines produce no output.
    QVERIFY(server.handleLine(QStringLiteral(R"({"jsonrpc":"2.0","method":"notifications/initialized"})")).isEmpty());
    QVERIFY(server.handleLine(QString()).isEmpty());

    // Invalid JSON is a parse error, not silence.
    const QString bad = server.handleLine(QStringLiteral("{not json"));
    const QJsonObject badObj = QJsonDocument::fromJson(bad.toUtf8()).object();
    QCOMPARE(badObj.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toInt(), -32700);

    // Batches answer with an array (notifications omitted).
    const QString batch = server.handleLine(
        QStringLiteral(R"([{"jsonrpc":"2.0","id":1,"method":"ping"},{"jsonrpc":"2.0","method":"notifications/initialized"}])"));
    const QJsonArray batchArr = QJsonDocument::fromJson(batch.toUtf8()).array();
    QCOMPARE(batchArr.size(), 1);
    QCOMPARE(batchArr.at(0).toObject().value(QStringLiteral("id")).toInt(), 1);
}

void TestMcp::searchCapture()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    port->feed(QByteArray("hello world"));
    QVERIFY(session.send(QByteArray("AB")));
    McpServer server(&session);

    auto search = [&server](const QJsonObject &args) {
        return structuredOf(server.handleRequest(toolCall(1, QStringLiteral("search_capture"), args)));
    };

    QJsonObject byText;
    byText.insert(QStringLiteral("pattern"), QStringLiteral("ELL")); // case-insensitive by default
    const QJsonObject textHit = search(byText);
    QCOMPARE(textHit.value(QStringLiteral("totalMatches")).toInt(), 1);
    QCOMPARE(textHit.value(QStringLiteral("matches")).toArray().at(0).toObject().value(QStringLiteral("text")).toString(),
             QStringLiteral("hello world"));

    QJsonObject byRegex;
    byRegex.insert(QStringLiteral("pattern"), QStringLiteral("h.*o"));
    byRegex.insert(QStringLiteral("regex"), true);
    QCOMPARE(search(byRegex).value(QStringLiteral("totalMatches")).toInt(), 1);

    QJsonObject byHex;
    byHex.insert(QStringLiteral("pattern"), QStringLiteral("41 42"));
    const QJsonObject hexHit = search(byHex);
    QCOMPARE(hexHit.value(QStringLiteral("totalMatches")).toInt(), 1);
    QCOMPARE(hexHit.value(QStringLiteral("matches")).toArray().at(0).toObject().value(QStringLiteral("direction")).toString(),
             QStringLiteral("tx"));

    // Invalid regex is reported as a tool error, not a crash or silence.
    QJsonObject badRegex;
    badRegex.insert(QStringLiteral("pattern"), QStringLiteral("["));
    badRegex.insert(QStringLiteral("regex"), true);
    const QJsonObject bad = server.handleRequest(toolCall(1, QStringLiteral("search_capture"), badRegex));
    QVERIFY(bad.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());
}

void TestMcp::serialLineToolsRequireSerialPort()
{
    Session session;
    auto *port = new FakePort; // not a SerialPortBackend
    session.setPort(port);
    QVERIFY(session.connectPort());
    McpServer server(&session);

    QJsonObject dtrArgs;
    dtrArgs.insert(QStringLiteral("on"), true);
    const QJsonObject dtr = server.handleRequest(toolCall(1, QStringLiteral("serial_set_dtr"), dtrArgs));
    QVERIFY(dtr.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());

    const QJsonObject lines = server.handleRequest(toolCall(2, QStringLiteral("serial_modem_lines")));
    QVERIFY(lines.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());

    const QJsonObject boot = server.handleRequest(toolCall(3, QStringLiteral("serial_esp32_boot")));
    QVERIFY(boot.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());

    // ...and the tools are advertised.
    const QJsonObject listed = server.handleRequest(request(3, QStringLiteral("tools/list")));
    const QJsonArray tools = listed.value(QStringLiteral("result")).toObject().value(QStringLiteral("tools")).toArray();
    QStringList names;
    for (const QJsonValue &t : tools)
        names.append(t.toObject().value(QStringLiteral("name")).toString());
    QVERIFY(names.contains(QStringLiteral("serial_set_dtr")));
    QVERIFY(names.contains(QStringLiteral("serial_modem_lines")));
}

void TestMcp::waitForPattern()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    McpServer server(&session);
    QString error;
    QVERIFY2(server.start(0, &error), qPrintable(error));

    // Already buffered: immediate answer without waiting.
    port->feed(QByteArray("already here"));
    QJsonObject readyArgs;
    readyArgs.insert(QStringLiteral("pattern"), QStringLiteral("already"));
    readyArgs.insert(QStringLiteral("timeoutMs"), 100);
    const QJsonObject ready = structuredOf(server.handleRequest(toolCall(1, QStringLiteral("wait_for_pattern"), readyArgs)));
    QVERIFY(ready.value(QStringLiteral("found")).toBool());
    QVERIFY(!ready.value(QStringLiteral("timedOut")).toBool());

    // Deferred: the HTTP response arrives only after matching traffic lands.
    {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, server.port());
        QVERIFY(socket.waitForConnected(2000));
        QJsonObject args;
        args.insert(QStringLiteral("pattern"), QStringLiteral("needle"));
        args.insert(QStringLiteral("timeoutMs"), 3000);
        sendHttp(socket, toolCall(9, QStringLiteral("wait_for_pattern"), args));
        QTest::qWait(250); // let the server register the pending wait first
        port->feed(QByteArray("needle arrived"));
        QJsonObject response;
        QVERIFY(readHttpResponse(socket, &response, 4000));
        const QJsonObject structured = structuredOf(response);
        QVERIFY(structured.value(QStringLiteral("found")).toBool());
        QVERIFY(structured.value(QStringLiteral("matches")).toArray().at(0).toObject().value(QStringLiteral("text"))
                    .toString().contains(QStringLiteral("needle")));
    }

    // Timeout: answered with found=false after the deadline.
    {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, server.port());
        QVERIFY(socket.waitForConnected(2000));
        QJsonObject args;
        args.insert(QStringLiteral("pattern"), QStringLiteral("never-arrives"));
        args.insert(QStringLiteral("timeoutMs"), 300);
        sendHttp(socket, toolCall(10, QStringLiteral("wait_for_pattern"), args));
        QJsonObject response;
        QVERIFY(readHttpResponse(socket, &response, 4000));
        const QJsonObject structured = structuredOf(response);
        QVERIFY(!structured.value(QStringLiteral("found")).toBool());
        QVERIFY(structured.value(QStringLiteral("timedOut")).toBool());
    }

    server.stop();
}

void TestMcp::saveCaptureTool()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    port->feed(QByteArray("AB"));
    McpServer server(&session);

    const QString csvPath = dir.filePath(QStringLiteral("cap.csv"));
    QJsonObject csvArgs;
    csvArgs.insert(QStringLiteral("path"), csvPath);
    const QJsonObject saved = structuredOf(server.handleRequest(toolCall(1, QStringLiteral("save_capture"), csvArgs)));
    QVERIFY(saved.value(QStringLiteral("saved")).toBool());
    QCOMPARE(saved.value(QStringLiteral("format")).toString(), QStringLiteral("csv"));
    QFile csv(csvPath);
    QVERIFY(csv.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(csv.readAll()).contains(QStringLiteral(",R,FAKE,41 42,AB")));

    const QString tsvPath = dir.filePath(QStringLiteral("cap.tsv"));
    QJsonObject tsvArgs;
    tsvArgs.insert(QStringLiteral("path"), tsvPath);
    tsvArgs.insert(QStringLiteral("format"), QStringLiteral("tsv"));
    const QJsonObject savedTsv = structuredOf(server.handleRequest(toolCall(2, QStringLiteral("save_capture"), tsvArgs)));
    QCOMPARE(savedTsv.value(QStringLiteral("format")).toString(), QStringLiteral("tsv"));
    QFile tsv(tsvPath);
    QVERIFY(tsv.open(QIODevice::ReadOnly));
    QVERIFY(QString::fromUtf8(tsv.readAll()).contains(QStringLiteral("\tR\tFAKE\t41 42")));

    QJsonObject badArgs;
    badArgs.insert(QStringLiteral("path"), dir.filePath(QStringLiteral("cap.bin")));
    badArgs.insert(QStringLiteral("format"), QStringLiteral("yaml"));
    const QJsonObject bad = server.handleRequest(toolCall(3, QStringLiteral("save_capture"), badArgs));
    QVERIFY(bad.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());
}

void TestMcp::controllerTools()
{
    Session session;
    McpServer server(&session);

    // No GUI controller wired up: honest tool errors, not crashes.
    const QJsonObject unlisted = server.handleRequest(toolCall(1, QStringLiteral("list_controller_widgets")));
    QVERIFY(unlisted.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());
    QJsonObject invokeArgs;
    invokeArgs.insert(QStringLiteral("id"), QStringLiteral("Pump"));
    const QJsonObject uninvoked = server.handleRequest(toolCall(2, QStringLiteral("controller_invoke"), invokeArgs));
    QVERIFY(uninvoked.value(QStringLiteral("result")).toObject().value(QStringLiteral("isError")).toBool());

    QString capturedId;
    QString capturedValue;
    server.setControllerLister([] {
        QJsonObject w;
        w.insert(QStringLiteral("id"), QStringLiteral("w1"));
        w.insert(QStringLiteral("name"), QStringLiteral("Pump"));
        return QJsonArray{w};
    });
    server.setControllerInvoker([&capturedId, &capturedValue](const QString &id, const QString &value, QString *error) {
        if (id == QStringLiteral("bad")) {
            *error = QStringLiteral("boom");
            return false;
        }
        capturedId = id;
        capturedValue = value;
        return true;
    });

    const QJsonObject listed = structuredOf(server.handleRequest(toolCall(3, QStringLiteral("list_controller_widgets"))));
    QCOMPARE(listed.value(QStringLiteral("widgets")).toArray().size(), 1);
    QCOMPARE(listed.value(QStringLiteral("widgets")).toArray().at(0).toObject().value(QStringLiteral("name")).toString(),
             QStringLiteral("Pump"));

    QJsonObject args;
    args.insert(QStringLiteral("id"), QStringLiteral("Pump"));
    args.insert(QStringLiteral("value"), QStringLiteral("1"));
    const QJsonObject invoked = structuredOf(server.handleRequest(toolCall(4, QStringLiteral("controller_invoke"), args)));
    QVERIFY(invoked.value(QStringLiteral("invoked")).toBool());
    QCOMPARE(capturedId, QStringLiteral("Pump"));
    QCOMPARE(capturedValue, QStringLiteral("1"));

    QJsonObject badArgs;
    badArgs.insert(QStringLiteral("id"), QStringLiteral("bad"));
    const QJsonObject bad = server.handleRequest(toolCall(5, QStringLiteral("controller_invoke"), badArgs));
    const QJsonObject badResult = bad.value(QStringLiteral("result")).toObject();
    QVERIFY(badResult.value(QStringLiteral("isError")).toBool());
    QVERIFY(badResult.value(QStringLiteral("content")).toArray().at(0).toObject().value(QStringLiteral("text")).toString().contains(QStringLiteral("boom")));
}

QTEST_MAIN(TestMcp)
#include "tst_mcp.moc"

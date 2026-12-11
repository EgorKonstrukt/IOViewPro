// SPDX-License-Identifier: MPL-2.0
// IOViewPro — hardware-in-the-loop serial backend test.
//
// Skipped by default: set IOVIEW_TEST_PORT (e.g. COM26 or /dev/ttyUSB0) to run
// against a real device. IOVIEW_TEST_BAUD overrides 115200. The device just
// has to emit bytes (any MCU log output); the test resets it via RTS and
// checks that the reader thread delivers what the device prints.
#include "core/McpServer.h"
#include "core/Session.h"
#include "io/SerialPortBackend.h"

#include <QFile>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace ioview;

class TestSerialHw : public QObject {
    Q_OBJECT
private:
    QString m_portName;
    int m_baud = 115200;

    SerialSettings settings() const
    {
        SerialSettings s;
        s.portName = m_portName;
        s.baudRate = m_baud;
        s.dtr = false; // idle GPIO0 high: normal boot, not flash mode
        s.rts = false;
        return s;
    }

private slots:
    void initTestCase()
    {
        m_portName = qEnvironmentVariable("IOVIEW_TEST_PORT");
        if (m_portName.isEmpty())
            QSKIP("Set IOVIEW_TEST_PORT (e.g. COM26) to run hardware-in-the-loop tests.");
        const int baud = qEnvironmentVariableIntValue("IOVIEW_TEST_BAUD");
        if (baud > 0)
            m_baud = baud;
    }

    void capturesDeviceOutput()
    {
        SerialPortBackend port(settings());
        QSignalSpy rx(&port, &AbstractPort::bytesReceived);
        QSignalSpy opened(&port, &AbstractPort::opened);
        QVERIFY(port.open());
        QCOMPARE(opened.count(), 1);
        QVERIFY(port.isOpen());
        QCOMPARE(port.displayName(), QStringLiteral("%1 @ %2").arg(m_portName).arg(m_baud));

        // Pulse EN low to get a fresh boot banner (GPIO0 stays high).
        port.setDtr(false);
        port.setRts(true);
        QTest::qWait(120);
        port.setRts(false);

        QTRY_VERIFY_WITH_TIMEOUT(rx.count() > 0, 5000);
        QByteArray all;
        for (const QList<QVariant> &args : rx)
            all += args.at(0).toByteArray();
        QVERIFY(!all.isEmpty());

        port.close();
        QVERIFY(!port.isOpen());
    }

    void lineControlAndModemLines()
    {
        SerialPortBackend port(settings());
        QVERIFY(port.open());
        const auto lines = port.modemLines();
        QVERIFY(lines.valid);
        QVERIFY(port.setDtr(false));
        QVERIFY(port.setRts(false));
        QVERIFY(port.sendBreak(50));
        port.close();
    }

    void mcpSerialLineToolsOnDevice()
    {
        Session session;
        auto *port = new SerialPortBackend(settings());
        session.setPort(port);
        QVERIFY(session.connectPort());
        McpServer server(&session);
        auto call = [&server](int id, const QString &name, const QJsonObject &args) {
            QJsonObject params;
            params.insert(QStringLiteral("name"), name);
            params.insert(QStringLiteral("arguments"), args);
            QJsonObject req;
            req.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
            req.insert(QStringLiteral("id"), id);
            req.insert(QStringLiteral("method"), QStringLiteral("tools/call"));
            req.insert(QStringLiteral("params"), params);
            return server.handleRequest(req).value(QStringLiteral("result")).toObject();
        };

        QJsonObject dtrArgs;
        dtrArgs.insert(QStringLiteral("on"), false);
        const QJsonObject dtr = call(1, QStringLiteral("serial_set_dtr"), dtrArgs);
        QVERIFY(!dtr.value(QStringLiteral("isError")).toBool());
        QVERIFY(!dtr.value(QStringLiteral("structuredContent")).toObject().value(QStringLiteral("on")).toBool());

        const QJsonObject lines = call(2, QStringLiteral("serial_modem_lines"), {});
        QVERIFY(!lines.value(QStringLiteral("isError")).toBool());
        QVERIFY(lines.value(QStringLiteral("structuredContent")).toObject().value(QStringLiteral("valid")).toBool());

        QJsonObject breakArgs;
        breakArgs.insert(QStringLiteral("ms"), 50);
        const QJsonObject brk = call(3, QStringLiteral("serial_send_break"), breakArgs);
        QVERIFY(!brk.value(QStringLiteral("isError")).toBool());

        session.disconnectPort();
    }

    void largeSendDeliversAllBytes()
    {
        Session session;
        auto *port = new SerialPortBackend(settings());
        session.setPort(port);
        QVERIFY(session.connectPort());
        QByteArray payload;
        payload.resize(16384);
        for (int i = 0; i < payload.size(); ++i)
            payload[i] = static_cast<char>(i % 251);
        QVERIFY(session.send(payload));
        QCOMPARE(session.txBytes(), qint64(payload.size()));
        session.disconnectPort();
    }

    void mcpEsp32SequencesOnDevice()
    {
        Session session;
        auto *port = new SerialPortBackend(settings());
        session.setPort(port);
        QVERIFY(session.connectPort());
        McpServer server(&session);
        auto call = [&server](int id, const QString &name) {
            QJsonObject params;
            params.insert(QStringLiteral("name"), name);
            params.insert(QStringLiteral("arguments"), QJsonObject{});
            QJsonObject req;
            req.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
            req.insert(QStringLiteral("id"), id);
            req.insert(QStringLiteral("method"), QStringLiteral("tools/call"));
            req.insert(QStringLiteral("params"), params);
            return server.handleRequest(req).value(QStringLiteral("result")).toObject();
        };

        // boot -> download mode, then run -> back to firmware (leave device sane).
        const QJsonObject boot = call(1, QStringLiteral("serial_esp32_boot"));
        QVERIFY(!boot.value(QStringLiteral("isError")).toBool());
        QCOMPARE(boot.value(QStringLiteral("structuredContent")).toObject().value(QStringLiteral("mode")).toString(),
                 QStringLiteral("boot"));
        const QJsonObject run = call(2, QStringLiteral("serial_esp32_run"));
        QVERIFY(!run.value(QStringLiteral("isError")).toBool());
        QCOMPARE(run.value(QStringLiteral("structuredContent")).toObject().value(QStringLiteral("mode")).toString(),
                 QStringLiteral("run"));
        session.disconnectPort();
    }

    void autoReconnectsAfterUnexpectedClose()
    {
        Session session;
        auto *port = new SerialPortBackend(settings());
        session.setPort(port);
        session.setAutoReconnect(true);
        QVector<bool> connectionEvents;
        connect(&session, &Session::connectionChanged, this,
                [&connectionEvents](bool open) { connectionEvents.push_back(open); });
        QVERIFY(session.connectPort());
        QVERIFY(session.isOpen());
        port->close(); // cable yank / driver reset: not a user disconnect
        QVERIFY(!session.isOpen());
        QTRY_VERIFY_WITH_TIMEOUT(session.isOpen(), 5000); // first back-off is 1 s
        QCOMPARE(connectionEvents, (QVector<bool>{true, false, true}));
        session.disconnectPort();
    }

    void sessionCapturesAndLogsDeviceOutput()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString logPath = dir.filePath(QStringLiteral("hw.tsv"));

        Session session;
        auto *port = new SerialPortBackend(settings());
        session.setPort(port);
        QString error;
        QVERIFY2(session.startLogging(logPath, &error), qPrintable(error));
        QVector<QVector<TrafficEntry>> batches;
        connect(&session, &Session::entriesReady, this,
                [&batches](const QVector<TrafficEntry> &b) { batches.push_back(b); });
        QVERIFY(session.connectPort());

        // Fresh boot banner from the device.
        port->setDtr(false);
        port->setRts(true);
        QTest::qWait(120);
        port->setRts(false);

        QTRY_VERIFY_WITH_TIMEOUT(!batches.isEmpty(), 5000);
        QVERIFY(session.rxBytes() > 0);
        QVERIFY(session.rxPackets() > 0);
        QCOMPARE(batches.first().first().direction, Direction::Rx);

        // TX path through the same pipeline (device may ignore the bytes).
        const QByteArray tx("ioview hw test\n");
        QVERIFY(session.send(tx));
        QCOMPARE(session.txBytes(), qint64(tx.size()));
        QCOMPARE(session.txPackets(), qint64(1));

        session.disconnectPort();
        session.stopLogging();
        QVERIFY(!session.isOpen());

        QFile f(logPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString logText = QString::fromUtf8(f.readAll());
        QVERIFY(logText.contains(QStringLiteral("\tR\t")));
        QVERIFY(logText.contains(QStringLiteral("\tT\t")));
    }
};

QTEST_MAIN(TestSerialHw)
#include "tst_SerialHw.moc"

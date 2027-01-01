// SPDX-License-Identifier: MPL-2.0
// IOViewPro — offscreen widget tests for the UI layer.
#include "core/Session.h"
#include "core/SettingsStore.h"
#include "io/UsbInfoProvider.h"
#include "ui/ConnectionPanel.h"
#include "ui/ControllerPanel.h"
#include "ui/CrcToolDialog.h"
#include "ui/EspPanel.h"
#include "ui/IconLoader.h"
#include "ui/MainWindow.h"
#include "ui/MonitorView.h"
#include "ui/SendPanel.h"
#include "ui/StatsPanel.h"
#include "ui/UsbPanel.h"

#include "FakePort.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTextCursor>
#include <QTreeWidget>
#include <QSpinBox>
#include <QDial>
#include <QSignalSpy>
#include <QSlider>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTest>
#include <QVector>

using namespace ioview;

namespace {

TrafficEntry makeEntry(const QByteArray &payload, Direction dir)
{
    TrafficEntry e;
    e.direction = dir;
    e.payload = payload;
    e.timestamp = QDateTime::fromString(QStringLiteral("2026-01-01T10:00:00.000"), Qt::ISODateWithMs);
    return e;
}
TrafficEntry rx(const QByteArray &payload) { return makeEntry(payload, Direction::Rx); }
TrafficEntry tx(const QByteArray &payload) { return makeEntry(payload, Direction::Tx); }

QLineEdit *lineEditByPlaceholder(QWidget *parent, const QString &needle)
{
    for (auto *le : parent->findChildren<QLineEdit *>())
        if (le->placeholderText().contains(needle))
            return le;
    return nullptr;
}

QComboBox *comboContaining(QWidget *parent, const QString &itemText)
{
    for (auto *cb : parent->findChildren<QComboBox *>())
        if (cb->findText(itemText) >= 0)
            return cb;
    return nullptr;
}

QPushButton *buttonWithText(QWidget *parent, const QString &text)
{
    for (auto *b : parent->findChildren<QPushButton *>())
        if (b->text() == text)
            return b;
    return nullptr;
}

} // namespace

class TestUi : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        // icons.qrc lives in the static ioview_ui library; referencing the init
        // symbol keeps the linker from discarding the resource object.
        Q_INIT_RESOURCE(icons);
    }

    void monitorRendersAndFilters();
    void monitorHexOffsetsArePerEntry();
    void monitorRxTxToggles();
    void monitorFindForwardBackwardAndWrap();
    void monitorRelativeTimestamps();
    void sendPanelHistoryNavigation();
    void sendPanelEncodesHexAndAscii();
    void sendPanelLoopRepeats();
    void sendPanelFileTransferStreamsAndCancels();
    void statsPanelResetCounters();
    void statsPanelDoesNotSpikeRateOnFirstRefresh();
    void controllerPanelBuildsAndSends();
    void connectionPanelRoundTripAndConnectedState();
    void iconsLoadFromResources();
    void mainWindowStartupOptions();
    void crcToolDialogComputesVectorsAndHandlesInvalidHex();
    void usbPanelTreeColumnsAndRefresh();
};

void TestUi::monitorRendersAndFilters()
{
    MonitorView view;
    auto *text = view.findChild<QPlainTextEdit *>();
    QVERIFY(text);
    QLineEdit *filter = lineEditByPlaceholder(&view, QStringLiteral("Filter"));
    QVERIFY(filter);

    view.appendEntries({rx(QByteArray("Hello"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("RX Hello")), 1000);

    // RX/TX are colored per entry (green / blue char formats).
    auto colorAt = [&text](const QString &needle) {
        const int pos = text->toPlainText().indexOf(needle);
        if (pos < 0)
            return QColor();
        QTextCursor cursor = text->textCursor();
        cursor.setPosition(pos);
        return cursor.charFormat().foreground().color();
    };
    QCOMPARE(colorAt(QStringLiteral("Hello")), QColor(QStringLiteral("#1fae5f")));
    view.appendEntries({tx(QByteArray("outgoing"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("outgoing")), 1000);
    QCOMPARE(colorAt(QStringLiteral("outgoing")), QColor(QStringLiteral("#2f8fe8")));

    // Plain-text filter hides rendering only.
    view.clearView();
    filter->setText(QStringLiteral("no-match"));
    view.appendEntries({rx(QByteArray("Hello"))});
    QTest::qWait(150);
    QVERIFY(!text->toPlainText().contains(QStringLiteral("Hello")));

    // Regex filter (/.../) matches the ASCII rendering.
    filter->setText(QStringLiteral("/hel+o/"));
    view.appendEntries({rx(QByteArray("Hello"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("Hello")), 1000);

    // Invalid regex shows everything but is flagged on the field.
    filter->setText(QStringLiteral("/[/"));
    QVERIFY(!filter->styleSheet().isEmpty());
    filter->setText(QString());
    QVERIFY(filter->styleSheet().isEmpty());
}

void TestUi::monitorHexOffsetsArePerEntry()
{
    MonitorView view;
    view.setViewMode(MonitorView::ViewMode::Hex);
    auto *text = view.findChild<QPlainTextEdit *>();
    QVERIFY(text);

    // Two same-direction entries in one batch share one continuous row.
    view.appendEntries({rx(QByteArray("AB")), rx(QByteArray("CD"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("41 42 43 44")), 1000);
    QVERIFY(text->toPlainText().contains(QStringLiteral("00000000")));
    QVERIFY(!text->toPlainText().contains(QStringLiteral("00000002")));

    // A direction change flushes the partial row: TX starts at 0x04.
    view.appendEntries({tx(QByteArray("EF"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("00000004")), 1000);

    // A hidden entry still advances the offset (no overlap after the pause).
    view.clearView();
    QCheckBox *txBox = nullptr;
    for (auto *cb : view.findChildren<QCheckBox *>())
        if (cb->text() == QStringLiteral("TX"))
            txBox = cb;
    QVERIFY(txBox);
    txBox->setChecked(false);
    view.appendEntries({rx(QByteArray("11")), tx(QByteArray("22")), rx(QByteArray("33"))});
    // The hidden 2-byte TX entry still occupies offsets 2-3: the next RX row
    // must start at 0x04, never overlap it.
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("00000004")), 1000);
    QVERIFY(text->toPlainText().contains(QStringLiteral("00000000")));
    QVERIFY(!text->toPlainText().contains(QStringLiteral("22")));

    // Bytes-per-row is selectable (8/16/32/64) and drives the dump layout.
    view.clearView();
    view.setHexBytesPerRow(8);
    QCOMPARE(view.hexBytesPerRow(), 8);
    view.appendEntries({rx(QByteArray("ABCDEFGHIJ"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("00000008  49 4A")), 1000);
}

void TestUi::monitorRxTxToggles()
{
    MonitorView view;
    auto *text = view.findChild<QPlainTextEdit *>();
    QCheckBox *rxBox = nullptr;
    QCheckBox *txBox = nullptr;
    for (auto *cb : view.findChildren<QCheckBox *>()) {
        if (cb->text() == QStringLiteral("RX"))
            rxBox = cb;
        if (cb->text() == QStringLiteral("TX"))
            txBox = cb;
    }
    QVERIFY(rxBox && txBox);
    txBox->setChecked(false);
    view.appendEntries({tx(QByteArray("outgoing"))});
    QTest::qWait(150);
    QVERIFY(!text->toPlainText().contains(QStringLiteral("outgoing")));
    view.appendEntries({rx(QByteArray("incoming"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("incoming")), 1000);

    // Line wrap toggle switches the plain-text edit mode.
    QVERIFY(view.lineWrap());
    view.setLineWrap(false);
    QVERIFY(!view.lineWrap());
    QCOMPARE(text->lineWrapMode(), QPlainTextEdit::NoWrap);
    view.setLineWrap(true);
    QCOMPARE(text->lineWrapMode(), QPlainTextEdit::WidgetWidth);
}

void TestUi::statsPanelResetCounters()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    port->feed(QByteArray("data"));
    QVERIFY(session.rxBytes() > 0);

    StatsPanel panel(&session);
    QPushButton *reset = buttonWithText(&panel, QStringLiteral("Reset counters"));
    QVERIFY(reset);
    reset->click();
    QCOMPARE(session.rxBytes(), qint64(0));
    QCOMPARE(session.rxPackets(), qint64(0));
    QCOMPARE(session.errors(), qint64(0));
}

void TestUi::statsPanelDoesNotSpikeRateOnFirstRefresh()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    port->feed(QByteArray("pre-existing traffic"));
    QVERIFY(session.rxBytes() > 0);

    StatsPanel panel(&session);
    QString rateText;
    for (auto *label : panel.findChildren<QLabel *>()) {
        if (label->text().contains(QStringLiteral("/s /"))) {
            rateText = label->text();
            break;
        }
    }
    QVERIFY2(!rateText.isEmpty(), "rate label not found");
    QCOMPARE(rateText, QStringLiteral("0 B/s / 0 B/s"));
}

void TestUi::monitorFindForwardBackwardAndWrap()
{
    MonitorView view;
    auto *text = view.findChild<QPlainTextEdit *>();
    QLineEdit *find = lineEditByPlaceholder(&view, QStringLiteral("Find"));
    QVERIFY(find);
    view.appendEntries({rx(QByteArray("alpha beta")), rx(QByteArray("gamma alpha"))});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().count(QStringLiteral("alpha")) == 2, 1000);

    find->setText(QStringLiteral("alpha"));
    // Match counter reflects the visible document.
    QString foundText;
    for (auto *label : view.findChildren<QLabel *>())
        if (label->text().contains(QStringLiteral("found")))
            foundText = label->text();
    QCOMPARE(foundText, QStringLiteral("2 found"));
    QTest::keyClick(find, Qt::Key_Return);
    const int first = text->textCursor().position();
    QCOMPARE(text->textCursor().selectedText(), QStringLiteral("alpha"));
    QTest::keyClick(find, Qt::Key_Return);
    const int second = text->textCursor().position();
    QVERIFY(second > first);
    // Past the last occurrence the search wraps to the top.
    QTest::keyClick(find, Qt::Key_Return);
    QVERIFY(text->textCursor().position() < second);
    // Shift+Enter searches backwards.
    const int beforeBack = text->textCursor().position();
    QTest::keyClick(find, Qt::Key_Return, Qt::ShiftModifier);
    QVERIFY(text->textCursor().position() != beforeBack);
    QCOMPARE(text->textCursor().selectedText(), QStringLiteral("alpha"));

    // /regex/ search syntax, including the match counter.
    find->setText(QStringLiteral("/alph+a/"));
    QString regexCount;
    for (auto *label : view.findChildren<QLabel *>())
        if (label->text().contains(QStringLiteral("found")))
            regexCount = label->text();
    QCOMPARE(regexCount, QStringLiteral("2 found"));
    QTest::keyClick(find, Qt::Key_Return);
    QCOMPARE(text->textCursor().selectedText(), QStringLiteral("alpha"));

    // Invalid regex is reported in the counter instead of searching.
    find->setText(QStringLiteral("/[/"));
    QString invalidText;
    for (auto *label : view.findChildren<QLabel *>())
        if (label->text() == QStringLiteral("invalid regex"))
            invalidText = label->text();
    QCOMPARE(invalidText, QStringLiteral("invalid regex"));
}

void TestUi::sendPanelLoopRepeats()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    SendPanel panel(&session);
    QLineEdit *input = lineEditByPlaceholder(&panel, QStringLiteral("Type bytes"));
    QVERIFY(input);
    input->setText(QStringLiteral("x"));
    auto *loop = panel.findChild<QCheckBox *>();
    QVERIFY(loop);
    QCOMPARE(loop->text(), QStringLiteral("Loop every"));
    auto *spin = panel.findChild<QSpinBox *>();
    QVERIFY(spin);
    spin->setValue(10);
    loop->setChecked(true);
    QTRY_VERIFY_WITH_TIMEOUT(port->written.size() >= 3, 1000);
    loop->setChecked(false);
    const int count = port->written.size();
    QTest::qWait(100);
    QCOMPARE(port->written.size(), count); // stopped cleanly
}

void TestUi::sendPanelEncodesHexAndAscii()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    SendPanel panel(&session);
    QComboBox *format = comboContaining(&panel, QStringLiteral("HEX"));
    QVERIFY(format);
    QLineEdit *input = lineEditByPlaceholder(&panel, QStringLiteral("Type bytes"));
    QVERIFY(input);
    QPushButton *send = buttonWithText(&panel, QStringLiteral("Send"));
    QVERIFY(send);

    format->setCurrentIndex(1); // HEX
    input->setText(QStringLiteral("48 65 6C 6C 6F"));
    send->click();
    QCOMPARE(port->written, QByteArray("Hello"));

    format->setCurrentIndex(0); // ASCII with C escapes
    input->setText(QStringLiteral("A\\x42"));
    send->click();
    QCOMPARE(port->written, QByteArray("HelloAB"));
}

void TestUi::sendPanelFileTransferStreamsAndCancels()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    SendPanel panel(&session);

    QByteArray content;
    content.resize(10000);
    for (int i = 0; i < content.size(); ++i)
        content[i] = static_cast<char>(i % 251);
    QTemporaryFile file;
    QVERIFY(file.open());
    QCOMPARE(file.write(content), qint64(content.size()));
    file.close();

    QSignalSpy finished(&panel, &SendPanel::fileTransferFinished);
    QVERIFY(panel.startFileTransfer(file.fileName()));
    QTRY_VERIFY_WITH_TIMEOUT(port->written.size() == content.size(), 5000);
    QCOMPARE(port->written, content);
    QTRY_VERIFY_WITH_TIMEOUT(finished.count() == 1, 2000);
    QVERIFY(finished.first().at(0).toBool());
    QVERIFY(!panel.isFileTransferActive());

    // Cancel stops the stream and reports failure exactly once.
    QTemporaryFile big;
    QVERIFY(big.open());
    QCOMPARE(big.write(QByteArray(5 * 1024 * 1024, 'y')), qint64(5 * 1024 * 1024));
    big.close();
    port->written.clear();
    finished.clear();
    QVERIFY(panel.startFileTransfer(big.fileName()));
    panel.cancelFileTransfer();
    QVERIFY(!panel.isFileTransferActive());
    const int afterCancel = port->written.size();
    QTest::qWait(200);
    QCOMPARE(port->written.size(), afterCancel);
    QCOMPARE(finished.count(), 1);
    QVERIFY(!finished.first().at(0).toBool());
}

void TestUi::connectionPanelRoundTripAndConnectedState()
{
    ConnectionPanel conn;
    conn.setSerialSelection(QStringLiteral("COM42"), 921600);
    QCOMPARE(conn.currentType(), PortType::Serial);
    const SerialSettings s = conn.serialSettings();
    QCOMPARE(s.portName, QStringLiteral("COM42"));
    QCOMPARE(s.baudRate, 921600);

    // The port combo is editable: a not-yet-enumerated name can be typed in.
    QComboBox *portBox = nullptr;
    for (auto *cb : conn.findChildren<QComboBox *>())
        if (cb->findData(QStringLiteral("COM42")) >= 0)
            portBox = cb;
    QVERIFY(portBox);
    portBox->setCurrentText(QStringLiteral("COM55"));
    QCOMPARE(conn.serialSettings().portName, QStringLiteral("COM55"));
}

void TestUi::iconsLoadFromResources()
{
    // Regression: the qrc prefix once doubled the "icons" segment, so every
    // icon silently fell back to the style defaults.
    QVERIFY(QFile::exists(QStringLiteral(":/icons/pause.svg")));
    QVERIFY(!IconLoader::icon(QStringLiteral("pause")).isNull());
    QVERIFY(!IconLoader::icon(QStringLiteral("send")).isNull());
}

void TestUi::mainWindowStartupOptions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // Isolate from the real user settings (same trick as tst_settings).
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings(QStringLiteral("IOViewPro"), QStringLiteral("IOViewPro")).clear();

    const QString logPath = dir.filePath(QStringLiteral("startup.tsv"));
    qint64 sizeWhileOpen = -1;
    {
        MainWindow window;
        QCOMPARE(window.windowTitle(), QStringLiteral("IOViewPro"));
        QVERIFY(window.findChild<EspPanel *>() != nullptr); // ESP tools dock exists
        // Preselect + logging, without connecting (no hardware in unit tests).
        window.applyStartupOptions(QStringLiteral("COM42"), 921600, false, logPath);
        sizeWhileOpen = QFileInfo(logPath).size();
    } // window destroyed: session and logger closed
    const qint64 sizeAfterClose = QFileInfo(logPath).size();

    QFile f(logPath);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString logText = QString::fromUtf8(f.readAll());
    QVERIFY2(logText.contains(QStringLiteral("# IOViewPro session log")),
             qPrintable(QStringLiteral("whileOpen=%1 afterClose=%2 content=%3")
                            .arg(sizeWhileOpen).arg(sizeAfterClose).arg(logText.left(120))));
}

void TestUi::controllerPanelBuildsAndSends()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    QSettings(QStringLiteral("IOViewPro"), QStringLiteral("IOViewPro")).clear();

    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    SettingsStore store;
    ControllerPanel panel(&session, &store);
    QCOMPARE(panel.widgetCount(), 0);

    ControllerWidget button;
    button.id = QStringLiteral("t-button");
    button.type = QStringLiteral("button");
    button.name = QStringLiteral("PingBtn");
    button.payload = QStringLiteral("PING");
    button.ending = 1;
    QVERIFY(panel.addWidget(button));
    QCOMPARE(panel.widgetCount(), 1);

    QPushButton *ping = buttonWithText(&panel, QStringLiteral("PingBtn"));
    QVERIFY(ping);
    ping->click();
    QCOMPARE(port->written, QByteArray("PING\n"));

    ControllerWidget slider;
    slider.id = QStringLiteral("t-slider");
    slider.type = QStringLiteral("slider");
    slider.name = QStringLiteral("SpeedCtl");
    slider.payload = QStringLiteral("SPEED=%v");
    slider.ending = 0;
    slider.minValue = 0;
    slider.maxValue = 100;
    slider.value = 50;
    QVERIFY(panel.addWidget(slider));
    auto *sliderWidget = panel.findChild<QSlider *>();
    QVERIFY(sliderWidget);
    sliderWidget->setValue(75);
    emit sliderWidget->sliderReleased();
    QCOMPARE(port->written, QByteArray("PING\nSPEED=75"));

    ControllerWidget led;
    led.id = QStringLiteral("t-led");
    led.type = QStringLiteral("led");
    led.name = QStringLiteral("ReadyLamp");
    led.payload = QStringLiteral("ready");
    QVERIFY(panel.addWidget(led));
    panel.onEntries({rx(QByteArray("device ready"))});
    QString ledStyle;
    for (auto *label : panel.findChildren<QLabel *>())
        if (label->text() == QStringLiteral("●"))
            ledStyle = label->styleSheet();
    QVERIFY(ledStyle.contains(QStringLiteral("#2fbf71")));

    // Programmatic activation by name/id (the path MCP uses).
    port->written.clear();
    QVERIFY(panel.activateWidget(QStringLiteral("pingbtn"), QString()));
    QCOMPARE(port->written, QByteArray("PING\n"));
    port->written.clear();
    QVERIFY(panel.activateWidget(QStringLiteral("t-slider"), QStringLiteral("33")));
    QCOMPARE(port->written, QByteArray("SPEED=33"));
    QString invokeError;
    QVERIFY(!panel.activateWidget(QStringLiteral("no-such-widget"), QString(), &invokeError));
    QVERIFY(!invokeError.isEmpty());
    QVERIFY(!panel.activateWidget(QStringLiteral("t-led"), QString(), &invokeError));
    QVERIFY(!invokeError.isEmpty());

    // Spin boxes coalesce rapid steps into one settled-value command.
    ControllerWidget spinW;
    spinW.id = QStringLiteral("t-spin");
    spinW.type = QStringLiteral("spin");
    spinW.name = QStringLiteral("PosCtl");
    spinW.payload = QStringLiteral("POS=%v");
    spinW.ending = 0;
    spinW.minValue = 0;
    spinW.maxValue = 100;
    QVERIFY(panel.addWidget(spinW));
    auto *spinBox = panel.findChild<QSpinBox *>();
    QVERIFY(spinBox);
    port->written.clear();
    spinBox->setValue(10);
    spinBox->setValue(20);
    spinBox->setValue(30);
    QTRY_COMPARE_WITH_TIMEOUT(port->written, QByteArray("POS=30"), 2000);

    // Knob (QDial) sends its settled value on release, like the slider.
    ControllerWidget dial;
    dial.id = QStringLiteral("t-dial");
    dial.type = QStringLiteral("dial");
    dial.name = QStringLiteral("VolCtl");
    dial.payload = QStringLiteral("VOL=%v");
    dial.ending = 0;
    dial.minValue = 0;
    dial.maxValue = 100;
    dial.value = 50;
    QVERIFY(panel.addWidget(dial));
    auto *dialWidget = panel.findChild<QDial *>();
    QVERIFY(dialWidget);
    port->written.clear();
    dialWidget->setValue(66);
    emit dialWidget->sliderReleased();
    QCOMPARE(port->written, QByteArray("VOL=66"));
    port->written.clear();
    QVERIFY(panel.activateWidget(QStringLiteral("t-dial"), QStringLiteral("20")));
    QCOMPARE(port->written, QByteArray("VOL=20"));

    // The layout persists through SettingsStore into a fresh panel instance.
    SettingsStore reloaded;
    QCOMPARE(reloaded.controllerWidgets().size(), 5);
    ControllerPanel panel2(&session, &reloaded);
    QCOMPARE(panel2.widgetCount(), 5);
}

void TestUi::monitorRelativeTimestamps()
{
    MonitorView view;
    auto *text = view.findChild<QPlainTextEdit *>();
    QVERIFY(text);
    auto mk = [](qint64 offsetMs, const char *payload) {
        TrafficEntry e;
        e.direction = Direction::Rx;
        e.payload = QByteArray(payload);
        e.timestamp = QDateTime::fromString(QStringLiteral("2026-01-01T10:00:00.000"), Qt::ISODateWithMs).addMSecs(offsetMs);
        return e;
    };

    view.setRelativeTimestamp(true);
    QVERIFY(view.relativeTimestamp());
    view.appendEntries({mk(0, "first"), mk(1500, "second")});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("[00:00:00.000] RX first")), 1000);
    QVERIFY(text->toPlainText().contains(QStringLiteral("[00:00:01.500] RX second")));

    view.setRelativeTimestamp(false);
    view.appendEntries({mk(2000, "third")});
    QTRY_VERIFY_WITH_TIMEOUT(text->toPlainText().contains(QStringLiteral("[10:00:02.000] RX third")), 1000);
}

void TestUi::sendPanelHistoryNavigation()
{
    Session session;
    auto *port = new FakePort;
    session.setPort(port);
    QVERIFY(session.connectPort());
    SendPanel panel(&session);
    QLineEdit *input = lineEditByPlaceholder(&panel, QStringLiteral("Type bytes"));
    QPushButton *send = buttonWithText(&panel, QStringLiteral("Send"));
    QVERIFY(input && send);

    input->setText(QStringLiteral("first"));
    send->click();
    input->setText(QStringLiteral("second"));
    send->click();

    input->setText(QStringLiteral("draft"));
    QTest::keyClick(input, Qt::Key_Up);
    QCOMPARE(input->text(), QStringLiteral("second"));
    QTest::keyClick(input, Qt::Key_Up);
    QCOMPARE(input->text(), QStringLiteral("first"));
    QTest::keyClick(input, Qt::Key_Down);
    QCOMPARE(input->text(), QStringLiteral("second"));
    // Past the newest entry the in-progress draft is restored.
    QTest::keyClick(input, Qt::Key_Down);
    QCOMPARE(input->text(), QStringLiteral("draft"));
}

void TestUi::crcToolDialogComputesVectorsAndHandlesInvalidHex()
{
    CrcToolDialog dlg;

    QComboBox *mode = nullptr;
    for (auto *cb : dlg.findChildren<QComboBox *>()) {
        if (cb->count() == 2 && cb->itemText(0) == QStringLiteral("ASCII")
            && cb->itemText(1) == QStringLiteral("HEX")) {
            mode = cb;
            break;
        }
    }
    QVERIFY(mode);
    QLineEdit *input = lineEditByPlaceholder(&dlg, QStringLiteral("e.g. Hello"));
    QVERIFY(input);
    QVector<QLabel *> selectable;
    for (auto *label : dlg.findChildren<QLabel *>()) {
        if (label->textInteractionFlags() & Qt::TextSelectableByMouse)
            selectable.append(label);
    }
    QCOMPARE(selectable.size(), 1);
    QLabel *result = selectable.first();

    mode->setCurrentIndex(0); // ASCII
    input->setText(QStringLiteral("123456789"));
    const QString out = result->text();
    QVERIFY2(out.contains(QStringLiteral("CRC-8: 0xf4"), Qt::CaseInsensitive), qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("Modbus: 0x4b37"), Qt::CaseInsensitive), qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("CCITT: 0x29b1"), Qt::CaseInsensitive), qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("CRC-32: 0xcbf43926"), Qt::CaseInsensitive), qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("SUM8: 0xdd"), Qt::CaseInsensitive), qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("SUM16: 0x01dd"), Qt::CaseInsensitive), qPrintable(out));
    QVERIFY2(out.contains(QStringLiteral("HEX: 31 32 33 34 35 36 37 38 39"), Qt::CaseInsensitive),
             qPrintable(out));

    // Same bytes through HEX mode produce exactly the same formatted output.
    const QString asciiResult = result->text();
    mode->setCurrentIndex(1); // HEX
    input->setText(QStringLiteral("31 32 33 34 35 36 37 38 39"));
    QCOMPARE(result->text(), asciiResult);

    // Invalid hex input shows the parse error instead of CRC rows.
    input->setText(QStringLiteral("zz"));
    QVERIFY(!result->text().isEmpty());
    QVERIFY2(!result->text().contains(QStringLiteral("CRC-8"), Qt::CaseInsensitive),
             qPrintable(result->text()));
    QVERIFY2(!result->text().contains(QStringLiteral("0x")), qPrintable(result->text()));
}

void TestUi::usbPanelTreeColumnsAndRefresh()
{
    UsbPanel panel;
    QTreeWidget *tree = panel.findChild<QTreeWidget *>(QStringLiteral("usbTree"));
    QVERIFY(tree);
    QCOMPARE(tree->columnCount(), 5);
    const QStringList expectedHeaders = {
        QStringLiteral("Device"), QStringLiteral("VID:PID"), QStringLiteral("Serial"),
        QStringLiteral("Location"), QStringLiteral("Detail")};
    for (int i = 0; i < expectedHeaders.size(); ++i)
        QCOMPARE(tree->headerItem()->text(i), expectedHeaders.at(i));

    QPushButton *refresh = buttonWithText(&panel, QStringLiteral("Refresh"));
    QVERIFY(refresh);

    const int devices = UsbInfoProvider::enumerate().size();
    const int expected = (devices == 0) ? 1 : devices;
    QCOMPARE(tree->topLevelItemCount(), expected);

    const QRegularExpression vidPid(QStringLiteral("^[0-9A-F]{4}:[0-9A-F]{4}$"));
    auto checkRows = [&](int count, bool expectPlaceholder) {
        if (expectPlaceholder) {
            QCOMPARE(count, 1);
            QVERIFY2(tree->topLevelItem(0)->text(0).contains(QStringLiteral("no USB devices"), Qt::CaseInsensitive),
                     qPrintable(tree->topLevelItem(0)->text(0)));
            return;
        }
        for (int i = 0; i < count; ++i) {
            QTreeWidgetItem *item = tree->topLevelItem(i);
            QVERIFY(!item->text(0).isEmpty());
            const QString vidpid = item->text(1);
            QVERIFY2(vidPid.match(vidpid).hasMatch() || vidpid == QStringLiteral("—"),
                     qPrintable(QStringLiteral("unexpected VID:PID cell: %1").arg(vidpid)));
        }
    };
    checkRows(expected, devices == 0);

    // Refresh rebuilds the tree; re-enumerate to tolerate hotplug during the run.
    refresh->click();
    const int after = UsbInfoProvider::enumerate().size();
    QCOMPARE(tree->topLevelItemCount(), after == 0 ? 1 : after);
    checkRows(after == 0 ? 1 : after, after == 0);
}

QTEST_MAIN(TestUi)
#include "tst_ui.moc"

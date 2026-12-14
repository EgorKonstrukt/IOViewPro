// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SettingsStore persistence, defaults and validation.
#include "core/SettingsStore.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace ioview;

class TestSettings : public QObject {
    Q_OBJECT
private:
    QTemporaryDir m_dir;

    void resetStore()
    {
        // Isolate the test from the real user settings: INI file in a temp dir.
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
        QSettings(QStringLiteral("IOViewPro"), QStringLiteral("IOViewPro")).clear();
    }

private slots:
    void init() { resetStore(); }

    void defaults();
    void serialRoundTrip();
    void clampsCorruptSerialValues();
    void macrosRoundTrip();
    void macrosTruncateToSlots();
    void viewModeClamped();
    void themeAndMcpDefaultsAndRoundTrip();
    void legacyDataLifecycle();
    void usbRoundTripAndClamps();
};

void TestSettings::defaults()
{
    SettingsStore store;
    QCOMPARE(store.lastPortType(), PortType::Serial);
    QCOMPARE(store.serial().baudRate, 115200);
    QCOMPARE(store.serial().dataBits, 8);
    QVERIFY(store.autoReconnect());
    QCOMPARE(store.viewMode(), 0);
    QVERIFY(store.showTimestamp());
    QCOMPARE(store.macros().size(), 8);
}

void TestSettings::serialRoundTrip()
{
    SerialSettings s;
    s.portName = QStringLiteral("COM7");
    s.baudRate = 921600;
    s.dataBits = 7;
    s.parity = 2;
    s.stopBits = 2;
    s.flowControl = 1;
    s.dtr = false;
    s.rts = true;
    {
        SettingsStore store;
        store.setSerial(s);
        store.setLastPortType(PortType::Udp);
    }
    SettingsStore reloaded; // fresh object: values must come back from disk
    const SerialSettings r = reloaded.serial();
    QCOMPARE(r.portName, s.portName);
    QCOMPARE(r.baudRate, s.baudRate);
    QCOMPARE(r.dataBits, s.dataBits);
    QCOMPARE(r.parity, s.parity);
    QCOMPARE(r.stopBits, s.stopBits);
    QCOMPARE(r.flowControl, s.flowControl);
    QCOMPARE(r.dtr, s.dtr);
    QCOMPARE(r.rts, s.rts);
    QCOMPARE(reloaded.lastPortType(), PortType::Udp);
}

void TestSettings::clampsCorruptSerialValues()
{
    {
        QSettings raw(QStringLiteral("IOViewPro"), QStringLiteral("IOViewPro"));
        raw.setValue(QStringLiteral("v2/serial/baudRate"), -5);
        raw.setValue(QStringLiteral("v2/serial/dataBits"), 99);
        raw.setValue(QStringLiteral("v2/serial/parity"), 42);
        raw.setValue(QStringLiteral("v2/serial/stopBits"), 0);
        raw.setValue(QStringLiteral("v2/serial/flowControl"), 7);
        raw.setValue(QStringLiteral("v2/conn/type"), 99);
        raw.setValue(QStringLiteral("v2/tcpClient/port"), 70000);
        raw.setValue(QStringLiteral("v2/tcpServer/listenPort"), 0);
        raw.setValue(QStringLiteral("v2/udp/localPort"), 99999);
        raw.setValue(QStringLiteral("v2/udp/remotePort"), 70000);
        raw.sync();
    }
    SettingsStore store;
    // Ports saturate into [1, 65535]; they must not wrap (70000 -> 4464).
    QCOMPARE(store.tcpClient().port, static_cast<quint16>(65535));
    QCOMPARE(store.tcpServer().listenPort, static_cast<quint16>(1));
    QCOMPARE(store.udp().localPort, static_cast<quint16>(65535));
    QCOMPARE(store.udp().remotePort, static_cast<quint16>(65535));
    const SerialSettings s = store.serial();
    QCOMPARE(s.baudRate, 110);      // clamped to the documented minimum
    QCOMPARE(s.dataBits, 8);
    QCOMPARE(s.parity, 4);
    QCOMPARE(s.stopBits, 1);
    QCOMPARE(s.flowControl, 2);
    QCOMPARE(store.lastPortType(), PortType::Serial); // out-of-range enum falls back
}

void TestSettings::macrosRoundTrip()
{
    QVector<Macro> macros;
    for (int i = 0; i < 8; ++i)
        macros.push_back(Macro{QStringLiteral("M%1").arg(i), QStringLiteral("payload-%1").arg(i), i % 2 == 0});
    SettingsStore store;
    store.setMacros(macros);
    const QVector<Macro> r = store.macros();
    QCOMPARE(r.size(), 8);
    for (int i = 0; i < 8; ++i) {
        QCOMPARE(r.at(i).name, macros.at(i).name);
        QCOMPARE(r.at(i).payload, macros.at(i).payload);
        QCOMPARE(r.at(i).isHex, macros.at(i).isHex);
    }
}

void TestSettings::macrosTruncateToSlots()
{
    QVector<Macro> macros;
    for (int i = 0; i < 10; ++i)
        macros.push_back(Macro{QStringLiteral("M%1").arg(i), QStringLiteral("p"), false});
    SettingsStore store;
    store.setMacros(macros); // warns, keeps the first eight
    QCOMPARE(store.macros().size(), 8);
    QCOMPARE(store.macros().at(7).name, QStringLiteral("M7"));
}

void TestSettings::viewModeClamped()
{
    SettingsStore store;
    store.setViewMode(9);
    QCOMPARE(store.viewMode(), 2);
    store.setViewMode(-3);
    QCOMPARE(store.viewMode(), 0);
}

void TestSettings::themeAndMcpDefaultsAndRoundTrip()
{
    {
        SettingsStore store;
        QVERIFY(!store.mcpEnabled());
        QCOMPARE(store.mcpPort(), quint16(4721));
        QCOMPARE(store.hexBytesPerRow(), 16);
        QVERIFY(!store.relativeTimestamp());
        store.setMcpEnabled(true);
        store.setMcpPort(14721);
        store.setHexBytesPerRow(32);
        store.setRelativeTimestamp(true);
    }
    SettingsStore reloaded;
    QVERIFY(reloaded.mcpEnabled());
    QCOMPARE(reloaded.mcpPort(), quint16(14721));
    QCOMPARE(reloaded.hexBytesPerRow(), 32);
    QVERIFY(reloaded.relativeTimestamp());
    reloaded.setHexBytesPerRow(7); // invalid widths fall back to 16
    QCOMPARE(reloaded.hexBytesPerRow(), 16);
    reloaded.setMcpPort(0); // clamped back into the valid listen range
    QCOMPARE(reloaded.mcpPort(), quint16(1));
}

void TestSettings::legacyDataLifecycle()
{
    { // scoped: a live QSettings cache must not shadow the legacy write below
        SettingsStore store;
        QVERIFY(!store.hasLegacyData());
    }

    // Simulate a 1.x install: legacy "v1/" keys written by the old app.
    {
        QSettings legacy(QStringLiteral("IOViewPro"), QStringLiteral("IOViewPro"));
        legacy.setValue(QStringLiteral("v1/serial/baudRate"), 9600);
        legacy.sync();
    }
    SettingsStore afterUpgrade;
    QVERIFY(afterUpgrade.hasLegacyData());
    QCOMPARE(afterUpgrade.serial().baudRate, 115200); // v2 defaults, v1 ignored

    afterUpgrade.clearLegacyData();
    QVERIFY(!afterUpgrade.hasLegacyData());

    // v2 round-trip is unaffected by the cleanup.
    afterUpgrade.setMcpPort(7777);
    SettingsStore reloaded;
    QCOMPARE(reloaded.mcpPort(), quint16(7777));
}

void TestSettings::usbRoundTripAndClamps()
{
    SettingsStore store;
    const UsbSettings d = store.usb();
    QCOMPARE(d.vid, quint16(0x303A));
    QCOMPARE(d.pid, quint16(0x1001));
    QCOMPARE(d.interfaceNumber, -1);
    QCOMPARE(d.transferType, 2);

    UsbSettings s;
    s.vid = 0x0403;
    s.pid = 0x6001;
    s.serial = QStringLiteral("FT1234");
    s.interfaceNumber = 1;
    s.transferType = 3;
    s.inEndpoint = 0x81;
    s.outEndpoint = 0x02;
    store.setUsb(s);
    const UsbSettings r = store.usb();
    QCOMPARE(r.vid, s.vid);
    QCOMPARE(r.pid, s.pid);
    QCOMPARE(r.serial, s.serial);
    QCOMPARE(r.interfaceNumber, s.interfaceNumber);
    QCOMPARE(r.transferType, s.transferType);
    QCOMPARE(r.inEndpoint, s.inEndpoint);
    QCOMPARE(r.outEndpoint, s.outEndpoint);

    // Corrupt values clamp instead of wrapping into a different device.
    const UsbSettings c = UsbSettings::fromMap({{QStringLiteral("vid"), 70000},
                                                {QStringLiteral("pid"), -1},
                                                {QStringLiteral("interfaceNumber"), 9999},
                                                {QStringLiteral("transferType"), 42}});
    QCOMPARE(c.vid, quint16(65535));
    QCOMPARE(c.interfaceNumber, 255);
    QCOMPARE(c.transferType, 2); // unknown types fall back to bulk
}

QTEST_MAIN(TestSettings)
#include "tst_settings.moc"

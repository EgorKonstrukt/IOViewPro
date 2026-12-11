// SPDX-License-Identifier: MPL-2.0
// IOViewPro — unit tests for the known USB-UART chip DB and MCU presets.
#include "core/PortSettings.h"
#include "io/SerialEnumerator.h"

#include <QTest>

using namespace ioview;

class TestKnownHardware : public QObject {
    Q_OBJECT
private slots:
    void chipLabels();
    void unknownChipIsEmpty();
    void presetsAreSane();
};

void TestKnownHardware::chipLabels()
{
    // ESP32 native USB (the "USB JTAG/serial debug unit" from Device Manager).
    QCOMPARE(SerialEnumerator::chipLabelFor(0x303A, 0x1001), QStringLiteral("Espressif USB-JTAG/Serial"));
    QCOMPARE(SerialEnumerator::chipLabelFor(0x1A86, 0x7523), QStringLiteral("CH340"));
    QCOMPARE(SerialEnumerator::chipLabelFor(0x10C4, 0xEA60), QStringLiteral("CP2102/CP210x"));
    QCOMPARE(SerialEnumerator::chipLabelFor(0x0403, 0x6001), QStringLiteral("FTDI FT232"));
}

void TestKnownHardware::unknownChipIsEmpty()
{
    QVERIFY(SerialEnumerator::chipLabelFor(0x1234, 0x5678).isEmpty());
}

void TestKnownHardware::presetsAreSane()
{
    const auto presets = serialPresets();
    QVERIFY(presets.size() >= 5);
    bool hasModbus = false;
    bool hasGps = false;
    for (const SerialPreset &p : presets) {
        QVERIFY(!p.name.isEmpty());
        QVERIFY(p.baudRate >= 110 && p.baudRate <= 4000000);
        QVERIFY(p.dataBits >= 5 && p.dataBits <= 8);
        QVERIFY(p.parity >= 0 && p.parity <= 4);
        QVERIFY(p.stopBits >= 1 && p.stopBits <= 3);
        QVERIFY(p.flowControl >= 0 && p.flowControl <= 2);
        hasModbus |= p.name.contains(QStringLiteral("Modbus"));
        hasGps |= p.name.contains(QStringLiteral("GPS"));
    }
    QVERIFY(hasModbus);
    QVERIFY(hasGps);
    // First preset is the ESP32 default path (matches USER_GUIDE).
    QVERIFY(presets.first().name.contains(QStringLiteral("ESP32")));
    QCOMPARE(presets.first().baudRate, 115200);
}

QTEST_MAIN(TestKnownHardware)
#include "tst_chips.moc"

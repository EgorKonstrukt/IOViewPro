// SPDX-License-Identifier: MPL-2.0
// IOViewPro — CRC reference vectors (Modbus manual, IEEE 802.3 check value).
#include "utils/Crc.h"

#include <QTest>

using namespace ioview;

class TestCrc : public QObject {
    Q_OBJECT
private slots:
    void modbusKnownVector();
    void ccittKnownVector();
    void crc32CheckValue();
    void emptyInput();
};

void TestCrc::modbusKnownVector()
{
    // "123456789" → 0x4B37 per the Modbus specification.
    QCOMPARE(Crc::crc16Modbus(QByteArray("123456789")), static_cast<quint16>(0x4B37));
}

void TestCrc::ccittKnownVector()
{
    // "123456789" → 0x29B1 for CRC-16/CCITT-FALSE.
    QCOMPARE(Crc::crc16Ccitt(QByteArray("123456789")), static_cast<quint16>(0x29B1));
}

void TestCrc::crc32CheckValue()
{
    // IEEE check value for "123456789".
    QCOMPARE(Crc::crc32(QByteArray("123456789")), static_cast<quint32>(0xCBF43926));
}

void TestCrc::emptyInput()
{
    QCOMPARE(Crc::crc16Modbus(QByteArray()), static_cast<quint16>(0xFFFF));
    QCOMPARE(Crc::crc32(QByteArray()), static_cast<quint32>(0x00000000));
}

// TODO: Crc::crc8, checksum8, checksum16, and empty-input crc16Ccitt are untested.
// Add vectors for crc8 (CRC-8/ATM), checksum8/16, ccitt-empty (0xFFFF).

QTEST_MAIN(TestCrc)
#include "tst_Crc.moc"

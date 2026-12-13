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
    void crc8KnownVector();
    void crc8CustomParams();
    void checksums();
    void binaryData();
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

void TestCrc::crc8KnownVector()
{
    // CRC-8/ATM catalogue check value for "123456789" (poly 0x07, init 0x00).
    QCOMPARE(Crc::crc8(QByteArray("123456789")), static_cast<quint8>(0xF4));
    QCOMPARE(Crc::crc8(QByteArray("\x01", 1)), static_cast<quint8>(0x07));
}

void TestCrc::crc8CustomParams()
{
    // Non-default init/poly: expected values computed from the CRC-8
    // definition (MSB-first), independent of this implementation.
    QCOMPARE(Crc::crc8(QByteArray("123456789"), 0x07, 0xFF), static_cast<quint8>(0xFB));
    QCOMPARE(Crc::crc8(QByteArray("123456789"), 0x31, 0x00), static_cast<quint8>(0xA2));
}

void TestCrc::checksums()
{
    // ASCII codes 0x31..0x39 sum to 0x1DD; checksum8 keeps the low byte.
    QCOMPARE(Crc::checksum8(QByteArray("123456789")), static_cast<quint8>(0xDD));
    QCOMPARE(Crc::checksum16(QByteArray("123456789")), static_cast<quint16>(0x01DD));
}

void TestCrc::binaryData()
{
    // NUL and high bytes must not be treated as terminators/sign-extended.
    // Expected values cross-checked against Python binascii (crc32) and
    // independent bitwise CRC definitions.
    const QByteArray data("\x00\xFF\x10", 3);
    QCOMPARE(Crc::crc8(data), static_cast<quint8>(0xA7));
    QCOMPARE(Crc::crc16Ccitt(data), static_cast<quint16>(0xDD52));
    QCOMPARE(Crc::crc32(data), static_cast<quint32>(0x71D23404));
    QCOMPARE(Crc::checksum8(data), static_cast<quint8>(0x0F));
    QCOMPARE(Crc::checksum16(data), static_cast<quint16>(0x010F));
}

void TestCrc::emptyInput()
{
    QCOMPARE(Crc::crc16Modbus(QByteArray()), static_cast<quint16>(0xFFFF));
    QCOMPARE(Crc::crc16Ccitt(QByteArray()), static_cast<quint16>(0xFFFF));
    QCOMPARE(Crc::crc8(QByteArray()), static_cast<quint8>(0x00));
    QCOMPARE(Crc::crc8(QByteArray(), 0x07, 0xFF), static_cast<quint8>(0xFF));
    QCOMPARE(Crc::crc32(QByteArray()), static_cast<quint32>(0x00000000));
    QCOMPARE(Crc::checksum8(QByteArray()), static_cast<quint8>(0x00));
    QCOMPARE(Crc::checksum16(QByteArray()), static_cast<quint16>(0x0000));
}

QTEST_MAIN(TestCrc)
#include "tst_Crc.moc"

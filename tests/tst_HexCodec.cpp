// SPDX-License-Identifier: MIT
// IOViewPro — unit tests for HexCodec (ASCII/HEX edge cases from real MCU logs).
#include "utils/HexCodec.h"

#include <QTest>

using namespace ioview;

class TestHexCodec : public QObject {
    Q_OBJECT
private slots:
    void parseSpaced();
    void parseCompact();
    void parseWithPrefixes();
    void parseRejectsGarbage();
    void parseRejectsOddNibbles();
    void roundTrip();
    void escapes();
};

void TestHexCodec::parseSpaced()
{
    const auto r = HexCodec::parse(QStringLiteral("48 65 6C 6C 6F"));
    QVERIFY(r.ok);
    QCOMPARE(r.bytes, QByteArray("Hello"));
}

void TestHexCodec::parseCompact()
{
    const auto r = HexCodec::parse(QStringLiteral("48656C6C6F"));
    QVERIFY(r.ok);
    QCOMPARE(r.bytes, QByteArray("Hello"));
}

void TestHexCodec::parseWithPrefixes()
{
    const auto r = HexCodec::parse(QStringLiteral("0x48, 0x65; 0x6C-0x6C:0x6F"));
    QVERIFY(r.ok);
    QCOMPARE(r.bytes, QByteArray("Hello"));
}

void TestHexCodec::parseRejectsGarbage()
{
    const auto r = HexCodec::parse(QStringLiteral("48 ZZ 65"));
    QVERIFY(!r.ok);
    QVERIFY(!r.error.isEmpty());
}

void TestHexCodec::parseRejectsOddNibbles()
{
    const auto r = HexCodec::parse(QStringLiteral("ABC"));
    QVERIFY(!r.ok);
}

void TestHexCodec::roundTrip()
{
    const QByteArray raw("Hello");
    QCOMPARE(HexCodec::parse(HexCodec::toSpacedHex(raw)).bytes, raw);
}

void TestHexCodec::escapes()
{
    QCOMPARE(HexCodec::fromEscapedAscii(QStringLiteral("A\\r\\n\\x42")), QByteArray("A\r\nB"));
}

QTEST_MAIN(TestHexCodec)
#include "tst_HexCodec.moc"

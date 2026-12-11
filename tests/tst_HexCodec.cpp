// SPDX-License-Identifier: MPL-2.0
// IOViewPro — unit tests for HexCodec (ASCII/HEX edge cases from real MCU logs).
#include "utils/HexCodec.h"

#include <QRandomGenerator>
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
    void hexDumpRows();
    void hexDumpOffsetAndWidth();
    void mixedView();
    void parseAndValidateAgree_data();
    void parseAndValidateAgree();
    void emptyAndPrefixOnly();
    void randomRoundTrip();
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
    // Every documented escape.
    QCOMPARE(HexCodec::fromEscapedAscii(QStringLiteral("\\t\\\\\\0\\a\\b\\f\\v")),
             QByteArray("\t\\\0\a\b\f\v", 7));
    // Invalid escapes stay verbatim instead of being swallowed.
    QCOMPARE(HexCodec::fromEscapedAscii(QStringLiteral("\\x4")), QByteArray("\\x4"));
    QCOMPARE(HexCodec::fromEscapedAscii(QStringLiteral("\\q")), QByteArray("\\q"));
    QCOMPARE(HexCodec::fromEscapedAscii(QStringLiteral("end\\")), QByteArray("end\\"));
}

void TestHexCodec::hexDumpRows()
{
    // 8-byte row: offset, cells, an extra gap after the 8th byte, ASCII gutter.
    const QString dump = HexCodec::toHexDump(QByteArray("Hello123"), 8, 0);
    QCOMPARE(dump, QStringLiteral("00000000  48 65 6C 6C 6F 31 32 33   |Hello123|\n"));
    // Two rows of four: offsets advance, short last row is padded.
    const QString twoRows = HexCodec::toHexDump(QByteArray("\x01\x02\x03\x04\x05"), 4, 0);
    const QStringList lines = twoRows.split(QChar(u'\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 2);
    QVERIFY(lines.at(0).startsWith(QStringLiteral("00000000  01 02 03 04 ")));
    QVERIFY(lines.at(1).startsWith(QStringLiteral("00000004  05 ")));
    // Non-printables render as '.' in the gutter.
    QVERIFY(HexCodec::toHexDump(QByteArray("\x00\xFF", 2), 16).contains(QStringLiteral("|..|")));
}

void TestHexCodec::hexDumpOffsetAndWidth()
{
    const QString dump = HexCodec::toHexDump(QByteArray("AB"), 16, 0x1234);
    QVERIFY(dump.startsWith(QStringLiteral("00001234  41 42 ")));
    // A zero/negative row width must not divide by zero.
    QVERIFY(!HexCodec::toHexDump(QByteArray("AB"), 0).isEmpty());
    QVERIFY(!HexCodec::toHexDump(QByteArray("AB"), -5).isEmpty());
}

void TestHexCodec::mixedView()
{
    const QByteArray input("\x00" "A" "\n" "\xFF", 4);
    QCOMPARE(HexCodec::toMixed(input), QStringLiteral("<00>A\n<FF>"));
    // Custom printable window: 0x00..0xFF all "printable" keeps raw Latin-1.
    const QByteArray all("\x41\x80", 2);
    QCOMPARE(HexCodec::toMixed(all, 0, 256), QString::fromLatin1(all));
}

void TestHexCodec::parseAndValidateAgree_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << QString();
    QTest::newRow("spaced") << QStringLiteral("48 65");
    QTest::newRow("prefix") << QStringLiteral("0x48 0X65");
    QTest::newRow("odd") << QStringLiteral("ABC");
    QTest::newRow("garbage") << QStringLiteral("48 ZZ");
    QTest::newRow("prefix only") << QStringLiteral("0x");
    QTest::newRow("trailing separator") << QStringLiteral("48-");
    QTest::newRow("prefix mid-run") << QStringLiteral("100x20");
}

void TestHexCodec::parseAndValidateAgree()
{
    QFETCH(QString, text);
    QString error;
    const bool valid = HexCodec::validateHex(text, &error);
    const HexParseResult parsed = HexCodec::parse(text);
    QCOMPARE(parsed.ok, valid);
    if (!valid)
        QVERIFY(!parsed.error.isEmpty());
    if (valid)
        QCOMPARE(HexCodec::hexDigitCount(text) % 2, 0); // whole bytes only
}

void TestHexCodec::emptyAndPrefixOnly()
{
    // 0x prefixes never swallow the digit that follows them.
    QCOMPARE(HexCodec::hexDigitCount(QStringLiteral("0x48")), 2);
    QCOMPARE(HexCodec::hexDigitCount(QStringLiteral("0x48 0x65")), 4);

    // Header contract: truly empty input is a successful empty decode...
    const auto empty = HexCodec::parse(QString());
    QVERIFY(empty.ok);
    QVERIFY(empty.bytes.isEmpty());
    // ...but a bare prefix is an error with a position.
    const auto prefix = HexCodec::parse(QStringLiteral("0x"));
    QVERIFY(!prefix.ok);
    QVERIFY(prefix.errorPos > 0);
}

void TestHexCodec::randomRoundTrip()
{
    QRandomGenerator rng(42);
    for (int iter = 0; iter < 200; ++iter) {
        const int size = rng.bounded(65);
        QByteArray raw;
        raw.resize(size);
        for (int i = 0; i < size; ++i)
            raw[i] = static_cast<char>(rng.bounded(256));
        const QString spaced = HexCodec::toSpacedHex(raw);
        QVERIFY(HexCodec::validateHex(spaced));
        QCOMPARE(HexCodec::parse(spaced).bytes, raw);
        QCOMPARE(HexCodec::hexDigitCount(spaced), size * 2);
        QCOMPARE(HexCodec::parse(HexCodec::toHex(raw, QChar(u','))).bytes, raw);
    }
}

QTEST_MAIN(TestHexCodec)
#include "tst_HexCodec.moc"

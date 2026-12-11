// SPDX-License-Identifier: MPL-2.0
// IOViewPro — FileLogger TSV output, sanitisation and rotation.
#include "core/FileLogger.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace ioview;

class TestLogger : public QObject {
    Q_OBJECT
private slots:
    void writesTsvRow();
    void sanitizesSource();
    void rotatesRepeatedly();
    void headerOnFreshFile();
};

void TestLogger::writesTsvRow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("session.tsv"));
    FileLogger log;
    QString error;
    QVERIFY2(log.open(path, 64 * 1024, &error), qPrintable(error));
    log.log(QStringLiteral("2026-01-01 10:00:00.000"), QChar(u'R'), QStringLiteral("COM3"),
            QByteArray("\x01\xAB"));
    log.close();

    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(f.readAll());
    QVERIFY(text.contains(QStringLiteral("2026-01-01 10:00:00.000\tR\tCOM3\t01 AB")));
}

void TestLogger::sanitizesSource()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("tabs.tsv"));
    FileLogger log;
    QVERIFY(log.open(path));
    log.log(QStringLiteral("T"), QChar(u'T'), QStringLiteral("a\tb\nc\rd"), QByteArray("00"));
    log.close();

    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QChar(u'\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 3); // header line 1 + header line 2 + one data row
    const QString &row = lines.last();
    QCOMPARE(row.count(QChar(u'\t')), 3); // exactly 4 TSV fields: the source cannot inject columns
    QVERIFY(row.contains(QStringLiteral("a b c d")));
}

void TestLogger::rotatesRepeatedly()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("rot.tsv"));
    FileLogger log;
    QVERIFY(log.open(path, 64 * 1024));
    const QByteArray big(32 * 1024, '\x55'); // hex row is ~96 KiB, above the 64 KiB limit
    log.log(QStringLiteral("m1"), QChar(u'R'), QStringLiteral("s"), big);
    log.log(QStringLiteral("m2"), QChar(u'R'), QStringLiteral("s"), QByteArray("01"));
    log.log(QStringLiteral("m3"), QChar(u'R'), QStringLiteral("s"), big);
    log.log(QStringLiteral("m4"), QChar(u'R'), QStringLiteral("s"), QByteArray("02"));
    log.close();

    auto readAll = [](const QString &p) {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly))
            return QByteArray();
        return f.readAll();
    };
    const QByteArray backup = readAll(path + QStringLiteral(".1"));
    const QByteArray current = readAll(path);
    QVERIFY(!backup.isEmpty());
    // Second rotation must have replaced the first backup (the old code failed
    // forever after the first rotation because rename cannot overwrite on Windows).
    QVERIFY(backup.contains("m2"));
    QVERIFY(backup.contains("m3"));
    QVERIFY(!backup.contains("m1"));
    QVERIFY(current.contains("m4"));
    QVERIFY(!current.contains("m2"));
}

void TestLogger::headerOnFreshFile()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("header.tsv"));
    FileLogger log;
    QVERIFY(log.open(path));
    qint64 sizeWhileOpen = QFileInfo(path).size();
    log.close();
    qint64 sizeAfterClose = QFileInfo(path).size();
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray content = f.readAll();
    QVERIFY2(content.contains("# IOViewPro session log"),
             qPrintable(QStringLiteral("whileOpen=%1 afterClose=%2 content=%3")
                            .arg(sizeWhileOpen).arg(sizeAfterClose).arg(QString::fromUtf8(content))));
}

QTEST_MAIN(TestLogger)
#include "tst_logger.moc"

// SPDX-License-Identifier: MPL-2.0
// IOViewPro — UsbRawBackend smoke tests (compile+run only with libusb build).
// No hardware needed: a nonexistent VID/PID must fail open() gracefully.
#include "io/PortFactory.h"
#include "io/UsbRawBackend.h"

#include <QSignalSpy>
#include <QTest>

using namespace ioview;

class TestUsbRaw : public QObject {
    Q_OBJECT
private slots:
    void missingDeviceFailsGracefully();
    void displayNameFormat();
};

void TestUsbRaw::missingDeviceFailsGracefully()
{
    UsbSettings s;
    s.vid = 0xFFFF;
    s.pid = 0xFFFF;
    UsbRawBackend backend(s);
    QSignalSpy errors(&backend, &AbstractPort::errorOccurred);
    QVERIFY(!backend.open());
    QVERIFY(!backend.isOpen());
    QCOMPARE(errors.count(), 1);
    QVERIFY(!backend.extraStatus().isEmpty());
    backend.close(); // must be a safe no-op after failed open
}

void TestUsbRaw::displayNameFormat()
{
    UsbSettings s;
    s.vid = 0x303A;
    s.pid = 0x1001;
    UsbRawBackend backend(s);
    QCOMPARE(backend.displayName(), QStringLiteral("USB 303A:1001"));
    QCOMPARE(backend.type(), PortType::Usb);
}

QTEST_MAIN(TestUsbRaw)
#include "tst_UsbRaw.moc"

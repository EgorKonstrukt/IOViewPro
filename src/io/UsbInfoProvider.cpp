// SPDX-License-Identifier: MIT
// IOViewPro — USB inventory implementation (SetupAPI / sysfs).
#include "io/UsbInfoProvider.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <setupapi.h>
// NOTE: usbiodef.h only *declares* GUID_DEVINTERFACE_USB_DEVICE (DEFINE_GUID
// without INITGUID); defining the well-known value locally avoids an extra
// link dependency and initguid.h side effects.
// USB device interface class {A5DCBF10-6530-11D2-901F-00C04FB951ED}.
static const GUID kGuidDevinterfaceUsbDevice = {
    0xA5DCBF10, 0x6530, 0x11D2, {0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED}};
#endif

namespace ioview {

#ifdef Q_OS_WIN

QVector<UsbDeviceInfo> UsbInfoProvider::enumerate()
{
    QVector<UsbDeviceInfo> out;
    HDEVINFO devs = SetupDiGetClassDevsW(&kGuidDevinterfaceUsbDevice, nullptr, nullptr,
                                        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devs == INVALID_HANDLE_VALUE)
        return out;

    SP_DEVINFO_DATA devInfo{};
    devInfo.cbSize = sizeof(devInfo);
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devs, i, &devInfo); ++i) {
        UsbDeviceInfo info;
        wchar_t buf[1024] = {};

        if (SetupDiGetDeviceRegistryPropertyW(devs, &devInfo, SPDRP_DEVICEDESC, nullptr,
                                              reinterpret_cast<BYTE *>(buf), sizeof(buf), nullptr))
            info.description = QString::fromWCharArray(buf);
        buf[0] = 0;
        if (SetupDiGetDeviceRegistryPropertyW(devs, &devInfo, SPDRP_MFG, nullptr,
                                              reinterpret_cast<BYTE *>(buf), sizeof(buf), nullptr))
            info.manufacturer = QString::fromWCharArray(buf);
        buf[0] = 0;
        if (SetupDiGetDeviceRegistryPropertyW(devs, &devInfo, SPDRP_HARDWAREID, nullptr,
                                              reinterpret_cast<BYTE *>(buf), sizeof(buf), nullptr)) {
            const QString all = QString::fromWCharArray(buf);
            info.hardwareId = all.split(QChar(u'\0'), Qt::SkipEmptyParts).value(0);
            static const QRegularExpression re(QStringLiteral("VID_([0-9A-Fa-f]{4}).*PID_([0-9A-Fa-f]{4})"));
            const auto m = re.match(info.hardwareId);
            if (m.hasMatch()) {
                info.vid = static_cast<quint16>(m.captured(1).toUShort(nullptr, 16));
                info.pid = static_cast<quint16>(m.captured(2).toUShort(nullptr, 16));
                // Serial is commonly the trailing HardwareID segment after the last backslash.
                const QString tail = info.hardwareId.section(QChar(u'\\'), -1);
                if (!tail.contains(QStringLiteral("VID_"), Qt::CaseInsensitive))
                    info.serial = tail;
            }
        }
        if (info.description.isEmpty() && info.hardwareId.isEmpty())
            continue;
        out.push_back(info);
    }
    SetupDiDestroyDeviceInfoList(devs);
    return out;
}

#elif defined(Q_OS_LINUX)

namespace {
QString readFirstLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readLine()).trimmed();
}
} // namespace

QVector<UsbDeviceInfo> UsbInfoProvider::enumerate()
{
    QVector<UsbDeviceInfo> out;
    const QDir sys(QStringLiteral("/sys/bus/usb/devices"));
    for (const QString &name : sys.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (name.startsWith(QStringLiteral("usb")))
            continue; // root hubs add noise; keep real devices
        const QString base = sys.filePath(name) + QChar(u'/');
        const QString vidStr = readFirstLine(base + QStringLiteral("idVendor"));
        const QString pidStr = readFirstLine(base + QStringLiteral("idProduct"));
        if (vidStr.isEmpty() || pidStr.isEmpty())
            continue;
        UsbDeviceInfo info;
        info.vid = static_cast<quint16>(vidStr.toUShort(nullptr, 16));
        info.pid = static_cast<quint16>(pidStr.toUShort(nullptr, 16));
        info.manufacturer = readFirstLine(base + QStringLiteral("manufacturer"));
        info.description = readFirstLine(base + QStringLiteral("product"));
        info.serial = readFirstLine(base + QStringLiteral("serial"));
        info.hardwareId = QStringLiteral("USB VID:PID=%1:%2").arg(vidStr.toUpper(), pidStr.toUpper());
        info.location = name;
        out.push_back(info);
    }
    return out;
}

#else

QVector<UsbDeviceInfo> UsbInfoProvider::enumerate()
{
    return {}; // macOS: system_profiler path planned; empty is honest for v1.
}

#endif

} // namespace ioview

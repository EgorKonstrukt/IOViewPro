// SPDX-License-Identifier: MPL-2.0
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
// USB device interface class {A5DCBF10-6530-11D2-901F-00C04FB951ED} = the
// well-known GUID_DEVINTERFACE_USB_DEVICE from usbiodef.h.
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
            // SPDRP_HARDWAREID is a null-separated multi-string list; fromWCharArray
            // stops at the first null. Walk all segments, concatenate with '&' so the
            // regex sees the whole list.
            QString hwAll;
            const wchar_t *p = buf;
            while (*p) {
                const QString seg = QString::fromWCharArray(p);
                p += seg.size() + 1; // step past this segment's null terminator
                if (!hwAll.isEmpty())
                    hwAll += QChar(u'&');
                hwAll += seg;
            }
            info.hardwareId = hwAll.section(QChar(u'&'), 0); // keep first segment
            static const QRegularExpression re(QStringLiteral("VID_([0-9A-Fa-f]{4}).*PID_([0-9A-Fa-f]{4})"));
            const auto m = re.match(hwAll);
            if (m.hasMatch()) {
                info.vid = static_cast<quint16>(m.captured(1).toUShort(nullptr, 16));
                info.pid = static_cast<quint16>(m.captured(2).toUShort(nullptr, 16));
            }
        }
        // The iSerial string is not in SPDRP_HARDWAREID; the device instance ID
        // ("USB\VID_x&PID_y\<serial-or-location>") is the only place SetupAPI
        // exposes it without opening the device.
        wchar_t instanceId[1024] = {};
        if (SetupDiGetDeviceInstanceIdW(devs, &devInfo, instanceId, ARRAYSIZE(instanceId), nullptr)) {
            const QString id = QString::fromWCharArray(instanceId);
            const QString tail = id.section(QChar(u'\\'), -1);
            if (!tail.isEmpty() && !tail.contains(QStringLiteral("VID_"), Qt::CaseInsensitive))
                info.serial = tail;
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
        bool okV = false, okP = false;
        const quint16 v = vidStr.toUShort(&okV, 16);
        const quint16 p = pidStr.toUShort(&okP, 16);
        if (!okV || !okP)
            continue; // malformed sysfs id values; skip this device honestly
        UsbDeviceInfo info;
        info.vid = v;
        info.pid = p;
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

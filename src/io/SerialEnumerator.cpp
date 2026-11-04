// SPDX-License-Identifier: MIT
// IOViewPro — serial port enumeration (SetupAPI on Windows, /dev scan on POSIX).
#include "io/SerialEnumerator.h"

#include <QDir>
#include <QRegularExpression>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <setupapi.h>
#include <devguid.h> // GUID_DEVINTERFACE_COMPORT
#endif

namespace ioview {

#ifdef Q_OS_WIN

namespace {
// Extract USB VID/PID from a HardwareID like "USB\VID_1A86&PID_7523&REV_...".
bool parseVidPid(const QString &hwId, quint16 &vid, quint16 &pid)
{
    static const QRegularExpression re(QStringLiteral("VID_([0-9A-Fa-f]{4}).*PID_([0-9A-Fa-f]{4})"));
    const auto m = re.match(hwId);
    if (!m.hasMatch())
        return false;
    vid = static_cast<quint16>(m.captured(1).toUShort(nullptr, 16));
    pid = static_cast<quint16>(m.captured(2).toUShort(nullptr, 16));
    return true;
}
} // namespace

QVector<SerialPortInfo> SerialEnumerator::availablePorts()
{
    QVector<SerialPortInfo> out;

    // 1) Authoritative COM list from the SERIALCOMM map (no SetupAPI guesswork).
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        DWORD index = 0;
        wchar_t valueName[256];
        BYTE data[256];
        while (true) {
            DWORD nameLen = ARRAYSIZE(valueName);
            DWORD dataLen = sizeof(data);
            DWORD valueType = 0;
            if (RegEnumValueW(key, index++, valueName, &nameLen, nullptr, &valueType, data, &dataLen) != ERROR_SUCCESS)
                break;
            if (valueType != REG_SZ)
                continue;
            SerialPortInfo info;
            info.portName = QString::fromWCharArray(reinterpret_cast<wchar_t *>(data));
            info.description = info.portName;
            out.push_back(info);
        }
        RegCloseKey(key);
    }

    // 2) Enrich with SetupAPI friendly names + USB VID/PID (device setup
    //    class enumeration; GUID_CLASS_COMPORT lives in devguid.h).
    HDEVINFO devs = SetupDiGetClassDevsW(&GUID_CLASS_COMPORT, nullptr, nullptr, DIGCF_PRESENT);
    if (devs != INVALID_HANDLE_VALUE) {
        SP_DEVINFO_DATA devInfo{};
        devInfo.cbSize = sizeof(devInfo);
        for (DWORD i = 0; SetupDiEnumDeviceInfo(devs, i, &devInfo); ++i) {
            wchar_t friendly[512] = {};
            if (!SetupDiGetDeviceRegistryPropertyW(devs, &devInfo, SPDRP_FRIENDLYNAME, nullptr,
                                                   reinterpret_cast<BYTE *>(friendly), sizeof(friendly), nullptr))
                continue;
            const QString friendlyStr = QString::fromWCharArray(friendly); // e.g. "USB-SERIAL CH340 (COM4)"
            static const QRegularExpression comRe(QStringLiteral("\\((COM\\d+)\\)"));
            const auto m = comRe.match(friendlyStr);
            if (!m.hasMatch())
                continue;
            const QString com = m.captured(1);
            wchar_t hwId[1024] = {};
            QString hwIdStr;
            if (SetupDiGetDeviceRegistryPropertyW(devs, &devInfo, SPDRP_HARDWAREID, nullptr,
                                                  reinterpret_cast<BYTE *>(hwId), sizeof(hwId), nullptr))
                hwIdStr = QString::fromWCharArray(hwId);
            for (auto &info : out) {
                if (info.portName.compare(com, Qt::CaseInsensitive) == 0) {
                    info.description = friendlyStr;
                    if (parseVidPid(hwIdStr, info.vid, info.pid)) {
                        info.isUsb = true;
                        info.hardwareId = QStringLiteral("USB VID:PID=%1:%2")
                                              .arg(info.vid, 4, 16, QChar(u'0'))
                                              .arg(info.pid, 4, 16, QChar(u'0'))
                                              .toUpper();
                    } else if (!hwIdStr.isEmpty()) {
                        info.hardwareId = hwIdStr.split(QChar(u'\0')).value(0);
                    }
                }
            }
        }
        SetupDiDestroyDeviceInfoList(devs);
    }
    return out;
}

#else

QVector<SerialPortInfo> SerialEnumerator::availablePorts()
{
    QVector<SerialPortInfo> out;
    const QDir dev(QStringLiteral("/dev"));
    const QStringList patterns = {
#ifdef Q_OS_MACOS
        QStringLiteral("cu.*"), QStringLiteral("tty.*"),
#else
        QStringLiteral("ttyS*"), QStringLiteral("ttyUSB*"), QStringLiteral("ttyACM*"), QStringLiteral("ttyAMA*"),
        QStringLiteral("rfcomm*"),
#endif
    };
    const auto entries = dev.entryList(patterns, QDir::System | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &e : entries) {
        SerialPortInfo info;
        info.portName = QStringLiteral("/dev/") + e;
        info.isUsb = e.startsWith(QStringLiteral("ttyUSB")) || e.startsWith(QStringLiteral("ttyACM"));
        info.description = info.portName + (info.isUsb ? QStringLiteral(" (USB)") : QString());
        out.push_back(info);
    }
    return out;
}

#endif

} // namespace ioview

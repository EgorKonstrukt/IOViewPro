// SPDX-License-Identifier: MPL-2.0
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

// Platform-pure VID/PID -> chip label table. Defined outside the Q_OS_WIN
// guard below: the POSIX branch of availablePorts() calls it too.
QString SerialEnumerator::chipLabelFor(quint16 vid, quint16 pid)
{
    // Keyed by (VID << 16) | PID. Covers the bridges and MCU USB functions
    // firmware engineers meet daily; unknown pairs honestly return "".
    // (Defined for every OS: the POSIX enumerator calls it too.)
    static const struct {
        quint32 key;
        const char *label;
    } kKnown[] = {
        {0x303A1001, "Espressif USB-JTAG/Serial"}, // ESP32-S2/S3/C3/C6/H2 native USB
        {0x10C4EA60, "CP2102/CP210x"},              // Silicon Labs (most ESP32 devkits)
        {0x1A867523, "CH340"},                      // WCH (cheap devkits, Arduinos)
        {0x04036001, "FTDI FT232"},                 // FTDI
        {0x04036014, "FTDI FT232H"},
        {0x067B2303, "Prolific PL2303"},
        {0x04835740, "STM32 Virtual COM"},         // STM32Cube CDC
        {0x2E8A0005, "RP2040 Virtual COM"},        // Raspberry Pi Pico
        {0x239A800B, "Adafruit nRF52 CDC"},        // Adafruit Feather nRF52
    };
    const quint32 key = (static_cast<quint32>(vid) << 16) | pid;
    for (const auto &e : kKnown) {
        if (e.key == key)
            return QString::fromLatin1(e.label);
    }
    return {};
}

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
            // RegEnumValueW: nameLen is in characters, dataLen in bytes; both
            // buffers are null-terminated on success.
            DWORD nameLen = ARRAYSIZE(valueName);
            DWORD dataLen = sizeof(data);
            DWORD valueType = 0;
            const LONG rc = RegEnumValueW(key, index++, valueName, &nameLen, nullptr, &valueType, data, &dataLen);
            if (rc == ERROR_MORE_DATA)
                continue; // value larger than our buffers: skip it, keep enumerating
            if (rc != ERROR_SUCCESS)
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
            // The picker already prefixes the COM name: drop the duplicate
            // "(COM4)" from the description ("COM4 - USB-SERIAL CH340").
            QString cleanDesc = friendlyStr;
            cleanDesc.remove(comRe);
            cleanDesc = cleanDesc.trimmed();
            wchar_t hwId[1024] = {};
            QString hwIdStr, hwIdFirst;
            if (SetupDiGetDeviceRegistryPropertyW(devs, &devInfo, SPDRP_HARDWAREID, nullptr,
                                                  reinterpret_cast<BYTE *>(hwId), sizeof(hwId), nullptr)) {
                // SPDRP_HARDWAREID is a null-separated multi-string list; fromWCharArray
                // stops at the first null, dropping later VID_/PID_ segments. Walk all
                // segments, concatenate with '&' so parseVidPid sees the whole list.
                const wchar_t *p = hwId;
                while (*p) {
                    const QString seg = QString::fromWCharArray(p);
                    p += seg.size() + 1; // step past this segment's null terminator
                    if (!hwIdStr.isEmpty())
                        hwIdStr += QChar(u'&');
                    hwIdStr += seg;
                }
                hwIdFirst = hwIdStr.section(QChar(u'&'), 0); // hardwareId keeps first segment
                for (auto &info : out) {
                    if (info.portName.compare(com, Qt::CaseInsensitive) == 0) {
                        info.description = cleanDesc;
                        if (parseVidPid(hwIdStr, info.vid, info.pid)) {
                            info.isUsb = true;
                            info.hardwareId = QStringLiteral("USB VID:PID=%1:%2")
                                                  .arg(info.vid, 4, 16, QChar(u'0'))
                                                  .arg(info.pid, 4, 16, QChar(u'0'))
                                                  .toUpper();
                            info.chipLabel = chipLabelFor(info.vid, info.pid);
                            if (!info.chipLabel.isEmpty())
                                info.description += QStringLiteral("  [%1]").arg(info.chipLabel);
                        } else if (!hwIdFirst.isEmpty()) {
                            info.hardwareId = hwIdFirst; // first segment of the multi-string
                        }
                    }
                }
            }
        }
        SetupDiDestroyDeviceInfoList(devs);
    }
    return out;
}

#else

#ifdef Q_OS_LINUX
namespace {
// Single-line sysfs/file reader (Linux USB lookup).
QString readSysLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readLine()).trimmed();
}
} // namespace
#endif // Q_OS_LINUX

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
        if (info.isUsb) {
#ifdef Q_OS_LINUX
            // Resolve /sys/class/tty/<name> -> .../ttyUSB0 -> parent USB device
            // carrying idVendor/idProduct. Best effort, silent on failure.
            QString link = QFile::symLinkTarget(QStringLiteral("/sys/class/tty/") + e);
            if (!link.isEmpty()) {
                QDir d(link);
                for (int up = 0; up < 3 && !info.vid; ++up) {
                    bool okV = false, okP = false;
                    const quint16 v = readSysLine(d.filePath(QStringLiteral("idVendor"))).toUShort(&okV, 16);
                    const quint16 p = readSysLine(d.filePath(QStringLiteral("idProduct"))).toUShort(&okP, 16);
                    if (okV && okP) {
                        info.vid = v;
                        info.pid = p;
                        info.hardwareId = QStringLiteral("USB VID:PID=%1:%2").arg(v, 4, 16, QChar(u'0')).arg(p, 4, 16, QChar(u'0')).toUpper();
                        info.chipLabel = chipLabelFor(v, p);
                        break;
                    }
                    d.cdUp();
                }
            }
#endif
        }
        info.description = info.portName + (info.isUsb ? QStringLiteral(" (USB)") : QString());
        if (!info.chipLabel.isEmpty())
            info.description += QStringLiteral("  [%1]").arg(info.chipLabel);
        out.push_back(info);
    }
    return out;
}

#endif

} // namespace ioview

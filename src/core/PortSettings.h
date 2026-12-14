// SPDX-License-Identifier: MPL-2.0
// IOViewPro — backend-agnostic connection settings (value types, QSettings-serializable).
#pragma once

#include <QVector>
#include <QString>
#include <QVariantMap>

namespace ioview {

/// Transport selected in the Connection panel.
enum class PortType { Serial, TcpClient, TcpServer, Udp, Usb };

/// Single source for the network defaults used by the settings structs,
/// their fromMap() fallbacks, the store, the UI pages and MCP schemas.
inline constexpr const char *kDefaultHost = "192.168.4.1"; ///< ESP soft-AP address.
inline constexpr quint16 kDefaultTcpPort = 3333;
inline constexpr quint16 kDefaultUdpPort = 4444;

inline QString portTypeName(PortType t)
{
    switch (t) {
    case PortType::Serial:
        return QStringLiteral("Serial");
    case PortType::TcpClient:
        return QStringLiteral("TCP client");
    case PortType::TcpServer:
        return QStringLiteral("TCP server");
    case PortType::Udp:
        return QStringLiteral("UDP");
    case PortType::Usb:
        return QStringLiteral("USB");
    }
    return QStringLiteral("?");
}

/// Serial line parameters. Baud is free-form to support non-standard MCU rates.
struct SerialSettings {
    QString portName;            ///< e.g. "COM3" or "/dev/ttyUSB0".
    int baudRate = 115200;       ///< Bits/s; 110..4000000 accepted, device decides.
    int dataBits = 8;            ///< 5..8.
    int parity = 0;              ///< 0=None 1=Odd 2=Even 3=Mark 4=Space.
    int stopBits = 1;            ///< 1 or 2 (2 needs 5 data bits on Windows).
    int flowControl = 0;         ///< 0=None 1=RTS/CTS 2=XON/XOFF.
    bool dtr = true;             ///< Assert DTR on open (many boards need it for reset-less run).
    bool rts = false;            ///< Assert RTS on open.

    QVariantMap toMap() const;
    static SerialSettings fromMap(const QVariantMap &m);
};

/// TCP client (outgoing) parameters.
struct TcpClientSettings {
    QString host = QString::fromLatin1(kDefaultHost);
    quint16 port = kDefaultTcpPort;
    int timeoutMs = 3000;

    static TcpClientSettings fromMap(const QVariantMap &m);
};

/// TCP server (listening) parameters.
struct TcpServerSettings {
    quint16 listenPort = kDefaultTcpPort;
    int maxClients = 8;

    static TcpServerSettings fromMap(const QVariantMap &m);
};

/// One-click line profile for a known MCU / bridge (baud + framing + flow).
/// Values mirror vendor defaults (esptool, Arduino IDE, STM32Cube, nRF SDK).
struct SerialPreset {
    QString name;      ///< UI label, e.g. "ESP32 (UART bridge)".
    int baudRate = 115200;
    int dataBits = 8;
    int parity = 0;
    int stopBits = 1;
    int flowControl = 0;
    bool dtr = true;   ///< Assert DTR on open (auto-reset circuits need it).
    bool rts = false;  ///< Assert RTS on open (idle-low for auto-reset circuits).
};

/// Built-in preset table (pure data, no OS calls — unit-testable).
QVector<SerialPreset> serialPresets();

/// UDP parameters: bound local port + default remote for unicast replies.
struct UdpSettings {
    quint16 localPort = kDefaultUdpPort;
    QString remoteHost = QString::fromLatin1(kDefaultHost);
    quint16 remotePort = kDefaultUdpPort;

    static UdpSettings fromMap(const QVariantMap &m);
};

/// Raw USB device parameters (libusb build only; see UsbRawBackend).
/// Zero endpoints / interfaceNumber -1 mean "auto-detect first match".
struct UsbSettings {
    quint16 vid = 0x303A; ///< ESP32-S3 native USB (common devkit default).
    quint16 pid = 0x1001;
    QString serial;       ///< Optional device serial to disambiguate twins.
    int interfaceNumber = -1; ///< -1 = first interface with an IN+OUT pair.
    int transferType = 2;     ///< libusb transfer type: 2=bulk, 3=interrupt.
    quint8 inEndpoint = 0;    ///< 0 = auto-detect (full endpoint address).
    quint8 outEndpoint = 0;   ///< 0 = auto-detect (full endpoint address).

    static UsbSettings fromMap(const QVariantMap &m);
};

} // namespace ioview

// SPDX-License-Identifier: MPL-2.0
// IOViewPro — QSettings facade: window state, last connection, macros, view toggles.
#pragma once

#include "core/PortSettings.h"

#include <QJsonArray>
#include <QSettings>
#include <QStringList>

namespace ioview {

/// Transmit macro slot (persisted).
struct Macro {
    QString name;     ///< Display label, e.g. "Reset".
    QString payload;  ///< Raw text as typed (interpreted per isHex).
    bool isHex = false;
};

/// Centralised persistence. Key layout is versioned ("v2/"); the 1.x layout
/// ("v1/") is deliberately not migrated — see hasLegacyData().
class SettingsStore {
public:
    SettingsStore();

    // -- legacy (1.x) data ---------------------------------------------------
    /// True while pre-2.0 "v1/" keys still exist on disk.
    bool hasLegacyData();
    /// Delete every legacy "v1/" key (the clean-slate confirmation).
    void clearLegacyData();

    // -- window -----------------------------------------------------------
    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray &g);
    QByteArray windowState() const;
    void setWindowState(const QByteArray &s);

    // -- connection --------------------------------------------------------
    PortType lastPortType() const;
    void setLastPortType(PortType t);
    SerialSettings serial() const;
    void setSerial(const SerialSettings &s);
    TcpClientSettings tcpClient() const;
    void setTcpClient(const TcpClientSettings &s);
    TcpServerSettings tcpServer() const;
    void setTcpServer(const TcpServerSettings &s);
    UdpSettings udp() const;
    void setUdp(const UdpSettings &s);
    UsbSettings usb() const;
    void setUsb(const UsbSettings &s);
    bool autoReconnect() const;
    void setAutoReconnect(bool on);

    // -- capture triggers -----------------------------------------------------
    QJsonArray captureTriggers() const;
    void setCaptureTriggers(const QJsonArray &rules);

    // -- MCP server (opt-in, localhost only) -----------------------------------
    bool mcpEnabled() const;
    void setMcpEnabled(bool on);
    quint16 mcpPort() const;
    void setMcpPort(quint16 port);

    // -- monitor ------------------------------------------------------------
    int viewMode() const; // 0=Text 1=Hex 2=Mixed
    void setViewMode(int m);
    bool showTimestamp() const;
    void setShowTimestamp(bool on);
    int hexBytesPerRow() const;
    void setHexBytesPerRow(int bytes);
    bool lineWrap() const;
    void setLineWrap(bool on);
    bool relativeTimestamp() const;
    void setRelativeTimestamp(bool on);

    // -- custom controller widgets ----------------------------------------------
    QJsonArray controllerWidgets() const;
    void setControllerWidgets(const QJsonArray &widgets);

    // -- macros --------------------------------------------------------------
    QVector<Macro> macros() const;
    void setMacros(const QVector<Macro> &macros);

private:
    QSettings m_settings;
};

} // namespace ioview

// SPDX-License-Identifier: MPL-2.0
#include "core/McpServer.h"

#include "core/PortSettings.h"
#include "core/Session.h"
#include "io/PortFactory.h"
#include "io/SerialEnumerator.h"
#include "io/SerialPortBackend.h"
#include "io/UsbInfoProvider.h"
#include "utils/HexCodec.h"
#include "utils/Timestamp.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QThread>

#include <cstdio>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <unistd.h>
#endif
#include "core/McpUtil.h"

namespace ioview {
using namespace mcp_detail;

QJsonObject McpServer::toolResult(const QJsonObject &structured)
{
    QJsonObject content;
    content.insert(QStringLiteral("type"), QStringLiteral("text"));
    content.insert(QStringLiteral("text"), QString::fromUtf8(QJsonDocument(structured).toJson(QJsonDocument::Compact)));
    QJsonObject result;
    result.insert(QStringLiteral("content"), QJsonArray{content});
    result.insert(QStringLiteral("structuredContent"), structured);
    result.insert(QStringLiteral("isError"), false);
    return result;
}

QJsonObject McpServer::toolErrorResult(const QString &message)
{
    QJsonObject content;
    content.insert(QStringLiteral("type"), QStringLiteral("text"));
    content.insert(QStringLiteral("text"), message);
    QJsonObject result;
    result.insert(QStringLiteral("content"), QJsonArray{content});
    result.insert(QStringLiteral("isError"), true);
    return result;
}

QJsonObject McpServer::makeToolsList() const
{
    QJsonArray tools;

    tools.append(toolDef(QStringLiteral("get_status"),
                         QStringLiteral("Current connection, statistics, buffer and logging state."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("list_serial_ports"),
                         QStringLiteral("Enumerate serial ports present on this host."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("list_usb_devices"),
                         QStringLiteral("Enumerate USB devices reported by the OS."),
                         schemaObject({})));

    {
        QJsonObject props;
        props.insert(QStringLiteral("port"), prop(QStringLiteral("string"), QStringLiteral("Serial port name, e.g. COM26 or /dev/ttyUSB0")));
        props.insert(QStringLiteral("baudRate"), intProp(QStringLiteral("Baud rate"), 110, 4000000, 115200));
        props.insert(QStringLiteral("dataBits"), intProp(QStringLiteral("Data bits 5..8"), 5, 8, 8));
        props.insert(QStringLiteral("parity"), prop(QStringLiteral("string"), QStringLiteral("none|odd|even|mark|space (or 0..4)")));
        props.insert(QStringLiteral("stopBits"), prop(QStringLiteral("string"), QStringLiteral("1 or 2")));
        props.insert(QStringLiteral("flowControl"), prop(QStringLiteral("string"), QStringLiteral("none|rtscts|xonlyxoff (or 0..2)")));
        props.insert(QStringLiteral("dtr"), prop(QStringLiteral("boolean"), QStringLiteral("Assert DTR on open")));
        props.insert(QStringLiteral("rts"), prop(QStringLiteral("boolean"), QStringLiteral("Assert RTS on open")));
        props.insert(QStringLiteral("autoReconnect"), prop(QStringLiteral("boolean"), QStringLiteral("Reconnect after unexpected close")));
        tools.append(toolDef(QStringLiteral("connect_serial"),
                             QStringLiteral("Open a serial port through the normal session pipeline."),
                             schemaObject(props, {QStringLiteral("port")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("host"), prop(QStringLiteral("string"), QStringLiteral("Remote host or IP")));
        props.insert(QStringLiteral("port"), intProp(QStringLiteral("Remote TCP port"), 1, 65535, kDefaultTcpPort));
        props.insert(QStringLiteral("timeoutMs"), intProp(QStringLiteral("Connect timeout"), 0, 60000, 3000));
        tools.append(toolDef(QStringLiteral("connect_tcp_client"),
                             QStringLiteral("Start an asynchronous TCP client connection; poll get_status for completion."),
                             schemaObject(props, {QStringLiteral("host"), QStringLiteral("port")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("listenPort"), intProp(QStringLiteral("Local listen port"), 1, 65535, kDefaultTcpPort));
        props.insert(QStringLiteral("maxClients"), intProp(QStringLiteral("Maximum simultaneous clients"), 1, 256, 8));
        tools.append(toolDef(QStringLiteral("connect_tcp_server"),
                             QStringLiteral("Listen for TCP clients; their traffic enters the same capture."),
                             schemaObject(props, {QStringLiteral("listenPort")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("localPort"), intProp(QStringLiteral("Local UDP bind port"), 0, 65535, kDefaultUdpPort));
        props.insert(QStringLiteral("remoteHost"), prop(QStringLiteral("string"), QStringLiteral("Default remote host")));
        props.insert(QStringLiteral("remotePort"), intProp(QStringLiteral("Default remote port"), 1, 65535, kDefaultUdpPort));
        tools.append(toolDef(QStringLiteral("connect_udp"),
                             QStringLiteral("Bind a UDP socket with a default remote endpoint."),
                             schemaObject(props, {QStringLiteral("localPort"), QStringLiteral("remoteHost"), QStringLiteral("remotePort")})));
    }
#ifdef IOVIEW_HAVE_LIBUSB
    {
        QJsonObject props;
        props.insert(QStringLiteral("vid"), intProp(QStringLiteral("USB vendor ID (decimal)"), 1, 65535, 0x303A));
        props.insert(QStringLiteral("pid"), intProp(QStringLiteral("USB product ID (decimal)"), 1, 65535, 0x1001));
        props.insert(QStringLiteral("serial"), prop(QStringLiteral("string"), QStringLiteral("Device serial (optional; empty = first match)")));
        props.insert(QStringLiteral("interface"), intProp(QStringLiteral("Interface number (-1 = auto-detect)"), -1, 255, -1));
        tools.append(toolDef(QStringLiteral("connect_usb"),
                             QStringLiteral("Open a raw USB device (libusb bulk transport) by VID/PID."),
                             schemaObject(props, {QStringLiteral("vid"), QStringLiteral("pid")})));
    }
#endif

    tools.append(toolDef(QStringLiteral("disconnect"),
                         QStringLiteral("Disconnect the current transport and cancel retries."),
                         schemaObject({})));
    {
        QJsonObject props;
        props.insert(QStringLiteral("text"), prop(QStringLiteral("string"), QStringLiteral("Text to send")));
        props.insert(QStringLiteral("escapes"), prop(QStringLiteral("boolean"), QStringLiteral("Interpret \\r \\n \\t \\\\ \\xNN escapes (default true)")));
        props.insert(QStringLiteral("ending"), prop(QStringLiteral("string"), QStringLiteral("none|lf|cr|crlf")));
        tools.append(toolDef(QStringLiteral("send_text"),
                             QStringLiteral("Send text/ASCII through the active transport."),
                             schemaObject(props, {QStringLiteral("text")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("hex"), prop(QStringLiteral("string"), QStringLiteral("Hex bytes, e.g. '48 65 6C' or '0x48,0x65'")));
        props.insert(QStringLiteral("ending"), prop(QStringLiteral("string"), QStringLiteral("none|lf|cr|crlf")));
        tools.append(toolDef(QStringLiteral("send_hex"),
                             QStringLiteral("Send raw bytes decoded from hex text."),
                             schemaObject(props, {QStringLiteral("hex")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("limit"), intProp(QStringLiteral("Most recent entries to return"), 1, 1000, 100));
        tools.append(toolDef(QStringLiteral("read_recent"),
                             QStringLiteral("Return the most recent captured traffic entries (oldest first)."),
                             schemaObject(props)));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("pattern"), prop(QStringLiteral("string"), QStringLiteral("Text or hex pattern to search for in captured entries")));
        props.insert(QStringLiteral("regex"), prop(QStringLiteral("boolean"), QStringLiteral("Treat pattern as a regular expression")));
        props.insert(QStringLiteral("caseSensitive"), prop(QStringLiteral("boolean"), QStringLiteral("Case-sensitive matching (default false)")));
        props.insert(QStringLiteral("limit"), intProp(QStringLiteral("Maximum matches to return"), 1, 1000, 50));
        tools.append(toolDef(QStringLiteral("search_capture"),
                             QStringLiteral("Search retained capture entries by text or hex pattern; returns matching entries."),
                             schemaObject(props, {QStringLiteral("pattern")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("pattern"), prop(QStringLiteral("string"), QStringLiteral("Text or hex pattern to wait for in captured entries")));
        props.insert(QStringLiteral("timeoutMs"), intProp(QStringLiteral("Max wait in milliseconds (0 = return immediately)"), 0, 300000, 10000));
        props.insert(QStringLiteral("regex"), prop(QStringLiteral("boolean"), QStringLiteral("Treat pattern as a regular expression")));
        props.insert(QStringLiteral("caseSensitive"), prop(QStringLiteral("boolean"), QStringLiteral("Case-sensitive matching (default false)")));
        props.insert(QStringLiteral("limit"), intProp(QStringLiteral("Maximum matches to return"), 1, 1000, 50));
        tools.append(toolDef(QStringLiteral("wait_for_pattern"),
                             QStringLiteral("Wait until a captured entry matches the pattern (or timeout). Returns found/timedOut plus matches."),
                             schemaObject(props, {QStringLiteral("pattern")})));
    }
    tools.append(toolDef(QStringLiteral("clear_capture"),
                         QStringLiteral("Drop all retained capture entries (the log file is unaffected)."),
                         schemaObject({})));
    {
        QJsonObject props;
        props.insert(QStringLiteral("enabled"), prop(QStringLiteral("boolean"), QStringLiteral("Enable auto-reconnect")));
        tools.append(toolDef(QStringLiteral("set_auto_reconnect"),
                             QStringLiteral("Toggle session auto-reconnect."),
                             schemaObject(props, {QStringLiteral("enabled")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("on"), prop(QStringLiteral("boolean"), QStringLiteral("Line asserted (true) or deasserted (false)")));
        tools.append(toolDef(QStringLiteral("serial_set_dtr"),
                             QStringLiteral("Assert or drop DTR on the connected serial port (ESP/Arduino reset circuits)."),
                             schemaObject(props, {QStringLiteral("on")})));
        tools.append(toolDef(QStringLiteral("serial_set_rts"),
                             QStringLiteral("Assert or drop RTS on the connected serial port."),
                             schemaObject(props, {QStringLiteral("on")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("ms"), intProp(QStringLiteral("BREAK duration in milliseconds (max 1000: the call blocks the UI thread)"), 1, 1000, 250));
        tools.append(toolDef(QStringLiteral("serial_send_break"),
                             QStringLiteral("Assert BREAK on the connected serial port."),
                             schemaObject(props)));
        tools.append(toolDef(QStringLiteral("serial_modem_lines"),
                             QStringLiteral("Read live modem input lines (CTS/DSR/DCD/RI) of the connected serial port."),
                             schemaObject({})));
        tools.append(toolDef(QStringLiteral("serial_esp32_boot"),
                             QStringLiteral("Reset a classic ESP32/ESP8266 devkit into ROM download mode (DTR=GPIO0, RTS=EN sequence)."),
                             schemaObject({})));
        tools.append(toolDef(QStringLiteral("serial_esp32_run"),
                             QStringLiteral("Reset a classic ESP32/ESP8266 devkit into flashed firmware (DTR=GPIO0, RTS=EN sequence)."),
                             schemaObject({})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("TSV log file path")));
        tools.append(toolDef(QStringLiteral("start_logging"),
                             QStringLiteral("Start appending captured traffic to a TSV log file."),
                             schemaObject(props, {QStringLiteral("path")})));
    }
    tools.append(toolDef(QStringLiteral("stop_logging"),
                         QStringLiteral("Stop TSV session logging."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("reset_stats"),
                         QStringLiteral("Zero RX/TX counters and restart uptime (capture buffer is kept)."),
                         schemaObject({})));
    tools.append(toolDef(QStringLiteral("list_controller_widgets"),
                         QStringLiteral("List the user's custom controller widgets (id, type, name, state)."),
                         schemaObject({})));
    {
        QJsonObject props;
        props.insert(QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("Widget id or name (case-insensitive)")));
        props.insert(QStringLiteral("value"), prop(QStringLiteral("string"), QStringLiteral("Value: number for slider/spin, 0/1/true/false/on/off for toggles, text for lineedit")));
        tools.append(toolDef(QStringLiteral("controller_invoke"),
                             QStringLiteral("Invoke a custom controller widget as if the user operated it."),
                             schemaObject(props, {QStringLiteral("id")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Destination file path")));
        props.insert(QStringLiteral("format"), prop(QStringLiteral("string"), QStringLiteral("csv|tsv (default: inferred from path suffix, else csv)")));
        tools.append(toolDef(QStringLiteral("save_capture"),
                             QStringLiteral("Write the retained capture buffer to a CSV or TSV file."),
                             schemaObject(props, {QStringLiteral("path")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("Destination .iovcap path")));
        tools.append(toolDef(QStringLiteral("save_capture_binary"),
                             QStringLiteral("Write the retained capture buffer to a binary .iovcap file (lossless)."),
                             schemaObject(props, {QStringLiteral("path")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral(".iovcap file to replay")));
        props.insert(QStringLiteral("intervalMs"), intProp(QStringLiteral("Pacing between entries (0 = all at once)"), 0, 60000, 0));
        tools.append(toolDef(QStringLiteral("replay_capture"),
                             QStringLiteral("Send a binary capture's payloads back to the connected device, paced by intervalMs."),
                             schemaObject(props, {QStringLiteral("path")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("pathA"), prop(QStringLiteral("string"), QStringLiteral("First .iovcap file")));
        props.insert(QStringLiteral("pathB"), prop(QStringLiteral("string"), QStringLiteral("Second .iovcap file")));
        tools.append(toolDef(QStringLiteral("diff_captures"),
                             QStringLiteral("Compare two .iovcap files entry by entry (direction + payload)."),
                             schemaObject(props, {QStringLiteral("pathA"), QStringLiteral("pathB")})));
    }
    {
        QJsonObject props;
        props.insert(QStringLiteral("rules"), prop(QStringLiteral("array"),
                                                   QStringLiteral("Array of {pattern, regex, caseSensitive, pre, post, path, direction} objects; empty clears.")));
        tools.append(toolDef(QStringLiteral("set_capture_triggers"),
                             QStringLiteral("Install capture triggers: on pattern match, a window of traffic is saved to a binary capture file."),
                             schemaObject(props, {QStringLiteral("rules")})));
    }

    QJsonObject result;
    result.insert(QStringLiteral("tools"), tools);
    return result;
}

} // namespace ioview


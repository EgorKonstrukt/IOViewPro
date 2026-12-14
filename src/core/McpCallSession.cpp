// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP tool handlers: session status, ports, logging, controller.
#include "core/McpServer.h"

#include "core/McpUtil.h"
#include "core/PortSettings.h"
#include "core/Session.h"
#include "io/SerialEnumerator.h"
#include "io/UsbInfoProvider.h"
#include <QJsonArray>

namespace ioview {
using namespace mcp_detail;

QJsonObject McpServer::callSessionTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                         QString *error) const
{
    *handled = false;
    auto fail = [ok, error](const QString &message) {
        *ok = false;
        *error = message;
        return QJsonObject{};
    };


    if (name == QStringLiteral("get_status")) {         *handled = true;         return statusObject();     }

    if (name == QStringLiteral("list_serial_ports")) {
    *handled = true;
        QJsonArray ports;
        for (const SerialPortInfo &p : SerialEnumerator::availablePorts()) {
            QJsonObject obj;
            obj.insert(QStringLiteral("name"), p.portName);
            obj.insert(QStringLiteral("description"), p.description);
            obj.insert(QStringLiteral("hardwareId"), p.hardwareId);
            obj.insert(QStringLiteral("chipLabel"), p.chipLabel);
            obj.insert(QStringLiteral("isUsb"), p.isUsb);
            obj.insert(QStringLiteral("vid"), static_cast<int>(p.vid));
            obj.insert(QStringLiteral("pid"), static_cast<int>(p.pid));
            ports.append(obj);
        }
        QJsonObject out;
        out.insert(QStringLiteral("ports"), ports);
        return out;
    }

    if (name == QStringLiteral("list_usb_devices")) {
    *handled = true;
        QJsonArray devices;
        for (const UsbDeviceInfo &d : UsbInfoProvider::enumerate()) {
            QJsonObject obj;
            obj.insert(QStringLiteral("description"), d.description);
            obj.insert(QStringLiteral("manufacturer"), d.manufacturer);
            obj.insert(QStringLiteral("serial"), d.serial);
            obj.insert(QStringLiteral("hardwareId"), d.hardwareId);
            obj.insert(QStringLiteral("location"), d.location);
            obj.insert(QStringLiteral("vid"), static_cast<int>(d.vid));
            obj.insert(QStringLiteral("pid"), static_cast<int>(d.pid));
            devices.append(obj);
        }
        QJsonObject out;
        out.insert(QStringLiteral("devices"), devices);
        return out;
    }

    if (name == QStringLiteral("save_capture")) {
    *handled = true;
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty())
            return fail(QStringLiteral("save_capture requires a file path."));
        QString format = args.value(QStringLiteral("format")).toString().trimmed().toLower();
        if (format.isEmpty())
            format = path.endsWith(QStringLiteral(".tsv"), Qt::CaseInsensitive) ? QStringLiteral("tsv")
                                                                                 : QStringLiteral("csv");
        if (format != QStringLiteral("csv") && format != QStringLiteral("tsv"))
            return fail(QStringLiteral("save_capture format must be csv or tsv."));
        QString saveError;
        const bool saved = format == QStringLiteral("csv") ? m_session->saveCaptureCsv(path, &saveError)
                                                            : m_session->saveCaptureTsv(path, &saveError);
        if (!saved)
            return fail(saveError.isEmpty() ? QStringLiteral("Cannot write capture file.") : saveError);
        QJsonObject out;
        out.insert(QStringLiteral("saved"), true);
        out.insert(QStringLiteral("path"), path);
        out.insert(QStringLiteral("format"), format);
        out.insert(QStringLiteral("entries"), m_session->bufferedEntries());
        return out;
    }

    if (name == QStringLiteral("list_controller_widgets")) {
    *handled = true;
        if (!m_controllerLister)
            return fail(QStringLiteral("No controller is configured in the GUI."));
        QJsonObject out;
        out.insert(QStringLiteral("widgets"), m_controllerLister());
        return out;
    }

    if (name == QStringLiteral("controller_invoke")) {
    *handled = true;
        const QString id = args.value(QStringLiteral("id")).toString().trimmed();
        if (id.isEmpty())
            return fail(QStringLiteral("controller_invoke requires a widget id or name."));
        if (!m_controllerInvoker)
            return fail(QStringLiteral("No controller is configured in the GUI."));
        const QString value = args.value(QStringLiteral("value")).toString();
        QString invokeError;
        if (!m_controllerInvoker(id, value, &invokeError))
            return fail(invokeError.isEmpty() ? QStringLiteral("Controller widget invocation failed.") : invokeError);
        QJsonObject out;
        out.insert(QStringLiteral("invoked"), true);
        out.insert(QStringLiteral("id"), id);
        return out;
    }

    if (name == QStringLiteral("start_logging")) {
    *handled = true;
        const QString path = args.value(QStringLiteral("path")).toString().trimmed();
        if (path.isEmpty())
            return fail(QStringLiteral("start_logging requires a file path."));
        QString logError;
        if (!m_session->startLogging(path, &logError))
            return fail(logError.isEmpty() ? QStringLiteral("Cannot open log file.") : logError);
        QJsonObject out;
        out.insert(QStringLiteral("logging"), true);
        out.insert(QStringLiteral("path"), m_session->logPath());
        return out;
    }

    if (name == QStringLiteral("stop_logging")) {
    *handled = true;
        m_session->stopLogging();
        QJsonObject out;
        out.insert(QStringLiteral("logging"), false);
        return out;
    }

    *ok = false;
    *error = QStringLiteral("unknown tool: %1").arg(name);
    return QJsonObject{};

    return QJsonObject{};
}


QJsonObject McpServer::statusObject() const
{
    QJsonObject out;
    const bool open = m_session && m_session->isOpen();
    out.insert(QStringLiteral("connected"), open);
    out.insert(QStringLiteral("version"), QStringLiteral(IOVIEW_VERSION));
    out.insert(QStringLiteral("uptimeMs"), m_session ? m_session->uptimeMs() : 0);
    out.insert(QStringLiteral("autoReconnect"), m_session ? m_session->autoReconnect() : false);
    out.insert(QStringLiteral("listening"), isListening());
    out.insert(QStringLiteral("mcpEndpoint"), endpoint());

    QJsonObject port;
    if (m_session && m_session->port()) {
        port.insert(QStringLiteral("type"), portTypeName(m_session->port()->type()));
        port.insert(QStringLiteral("displayName"), m_session->port()->displayName());
        port.insert(QStringLiteral("extraStatus"), m_session->port()->extraStatus());
    }
    out.insert(QStringLiteral("port"), port);
    out.insert(QStringLiteral("displayName"), m_session ? m_session->displayName() : QString());
    out.insert(QStringLiteral("stats"), statsObject());

    QJsonObject logging;
    logging.insert(QStringLiteral("active"), m_session ? m_session->isLogging() : false);
    logging.insert(QStringLiteral("path"), m_session ? m_session->logPath() : QString());
    out.insert(QStringLiteral("logging"), logging);
    return out;
}

QJsonObject McpServer::statsObject() const
{
    QJsonObject stats;
    if (m_session) {
        stats.insert(QStringLiteral("rxBytes"), m_session->rxBytes());
        stats.insert(QStringLiteral("txBytes"), m_session->txBytes());
        stats.insert(QStringLiteral("rxPackets"), m_session->rxPackets());
        stats.insert(QStringLiteral("txPackets"), m_session->txPackets());
        stats.insert(QStringLiteral("errors"), m_session->errors());
        stats.insert(QStringLiteral("bufferedEntries"), m_session->bufferedEntries());
        stats.insert(QStringLiteral("bufferedBytes"), m_session->bufferedBytes());
        stats.insert(QStringLiteral("droppedEntries"), m_session->droppedEntries());
        stats.insert(QStringLiteral("appendedEntries"), m_session->buffer().appendedCount());
    }
    return stats;
}

} // namespace ioview


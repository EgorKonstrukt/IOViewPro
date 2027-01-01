// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MCP tool handlers: serial line control.
#include "core/McpServer.h"

#include "core/McpUtil.h"
#include "core/Session.h"
#include "io/AbstractPort.h"
#include <QThread>

namespace ioview {
using namespace mcp_detail;

QJsonObject McpServer::callSerialLineTool(const QString &name, const QJsonObject &args, bool *handled, bool *ok,
                                            QString *error) const
{
    *handled = false;
    auto fail = [ok, error](const QString &message) {
        *ok = false;
        *error = message;
        return QJsonObject{};
    };


    if (name == QStringLiteral("serial_set_dtr") || name == QStringLiteral("serial_set_rts")) {
    *handled = true;
        AbstractPort *serialPort = m_session->port();
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        if (!args.contains(QStringLiteral("on")) || !args.value(QStringLiteral("on")).isBool())
            return fail(QStringLiteral("%1 requires boolean on.").arg(name));
        const bool on = args.value(QStringLiteral("on")).toBool();
        const bool okLine = name == QStringLiteral("serial_set_dtr") ? serialPort->setDtr(on) : serialPort->setRts(on);
        if (!okLine)
            return fail(QStringLiteral("%1 failed (driver refused).").arg(name));
        QJsonObject out;
        out.insert(QStringLiteral("line"), name == QStringLiteral("serial_set_dtr") ? QStringLiteral("dtr") : QStringLiteral("rts"));
        out.insert(QStringLiteral("on"), on);
        return out;
    }

    if (name == QStringLiteral("serial_send_break")) {
    *handled = true;
        AbstractPort *serialPort = m_session->port();
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        const int ms = qBound(1, static_cast<int>(args.value(QStringLiteral("ms")).toDouble(250)), 1000);
        if (!serialPort->sendBreak(ms))
            return fail(QStringLiteral("serial_send_break failed (driver refused)."));
        QJsonObject out;
        out.insert(QStringLiteral("breakMs"), ms);
        return out;
    }

    if (name == QStringLiteral("serial_modem_lines")) {
    *handled = true;
        AbstractPort *serialPort = m_session->port();
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        const AbstractPort::ModemLines lines = serialPort->modemLines();
        if (!lines.valid)
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        QJsonObject out;
        out.insert(QStringLiteral("cts"), lines.cts);
        out.insert(QStringLiteral("dsr"), lines.dsr);
        out.insert(QStringLiteral("dcd"), lines.dcd);
        out.insert(QStringLiteral("ri"), lines.ri);
        out.insert(QStringLiteral("valid"), lines.valid);
        return out;
    }

    if (name == QStringLiteral("serial_esp32_boot") || name == QStringLiteral("serial_esp32_run")) {
    *handled = true;
        AbstractPort *serialPort = m_session->port();
        if (!serialPort || !m_session->isOpen())
            return fail(QStringLiteral("Serial line control requires an open serial port."));
        const bool boot = name == QStringLiteral("serial_esp32_boot");
        // Canonical esptool auto-reset sequences (blocking ~200 ms total,
        // like serial_send_break). Re-check openness between steps: the
        // cable may have been yanked mid-sequence.
        bool seqOk = true;
        auto step = [&serialPort, &seqOk](bool dtr) {
            seqOk = serialPort->setDtr(dtr) && seqOk;
        };
        if (boot) {
            step(false); // GPIO0 = HIGH (idle)
            seqOk = serialPort->setRts(true) && seqOk; // EN = LOW (hold reset)
            QThread::msleep(100);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            step(true); // GPIO0 = LOW (sampled on reset release -> download)
            seqOk = serialPort->setRts(false) && seqOk; // EN = HIGH (boot)
            QThread::msleep(50);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            step(false); // release GPIO0 for the flasher
        } else {
            step(false); // GPIO0 = HIGH (normal boot from flash)
            QThread::msleep(50);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            seqOk = serialPort->setRts(true) && seqOk; // EN = LOW (hold reset)
            QThread::msleep(100);
            if (!serialPort->isOpen())
                return fail(QStringLiteral("ESP32 sequence aborted: port closed."));
            seqOk = serialPort->setRts(false) && seqOk; // EN = HIGH (run firmware)
        }
        if (!seqOk)
            return fail(QStringLiteral("ESP32 sequence failed (driver refused)."));
        QJsonObject out;
        out.insert(QStringLiteral("mode"), boot ? QStringLiteral("boot") : QStringLiteral("run"));
        out.insert(QStringLiteral("ok"), true);
        return out;
    }

    return QJsonObject{};
}

} // namespace ioview


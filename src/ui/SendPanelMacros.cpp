// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SendPanel macro table (load/save/fire).
#include "ui/SendPanel.h"

#include "core/Session.h"
#include "utils/HexCodec.h"

#include <QTableWidget>

namespace ioview {

void SendPanel::setMacros(const QVector<Macro> &macros)
{
    m_macroTable->blockSignals(true);
    for (int r = 0; r < 8; ++r) {
        const Macro m = (r < macros.size()) ? macros.at(r) : Macro{};
        auto *name = new QTableWidgetItem(m.name.isEmpty() ? tr("F%1").arg(r + 1) : m.name);
        auto *payload = new QTableWidgetItem(m.payload);
        auto *hex = new QTableWidgetItem();
        hex->setCheckState(m.isHex ? Qt::Checked : Qt::Unchecked);
        m_macroTable->setItem(r, 0, name);
        m_macroTable->setItem(r, 1, payload);
        m_macroTable->setItem(r, 2, hex);
    }
    m_macroTable->blockSignals(false);
}

void SendPanel::onMacroDoubleClicked(int row, int)
{
    const QString payloadText = m_macroTable->item(row, 1) ? m_macroTable->item(row, 1)->text() : QString();
    const bool hex = m_macroTable->item(row, 2)
        && m_macroTable->item(row, 2)->checkState() == Qt::Checked;
    // Check parse .ok for hex mode — invalid HEX yields empty/garbage bytes with no error otherwise
    QByteArray bytes;
    if (hex) {
        const HexParseResult r = HexCodec::parse(payloadText);
        if (!r.ok) {
            emit transmitError(r.error);
            return;
        }
        bytes = r.bytes;
    } else {
        bytes = HexCodec::fromEscapedAscii(payloadText);
    }
    if (bytes.isEmpty()) {
        emit transmitError(tr("Macro %1 is empty.").arg(row + 1));
        return;
    }
    if (!m_session || !m_session->send(bytes))
        emit transmitError(tr("Not connected — macro not sent."));
}

QVector<Macro> SendPanel::macros() const
{
    QVector<Macro> out;
    for (int r = 0; r < 8; ++r) {
        Macro m;
        m.name = m_macroTable->item(r, 0) ? m_macroTable->item(r, 0)->text() : QString();
        m.payload = m_macroTable->item(r, 1) ? m_macroTable->item(r, 1)->text() : QString();
        m.isHex = m_macroTable->item(r, 2) && m_macroTable->item(r, 2)->checkState() == Qt::Checked;
        out.push_back(m);
    }
    return out;
}

} // namespace ioview


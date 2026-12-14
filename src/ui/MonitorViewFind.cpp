// SPDX-License-Identifier: MPL-2.0
// IOViewPro — MonitorView find/filter helpers.
#include "ui/MonitorView.h"
#include "ui/Palette.h"

#include "utils/HexCodec.h"

#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QTextDocument>

namespace ioview {

void MonitorView::updateFindCount()
{
    if (!m_findCount || !m_findEdit)
        return;
    const QString needle = m_findEdit->text().trimmed();
    if (needle.isEmpty()) {
        m_findCount->clear();
        return;
    }
    const QString plain = m_text->toPlainText();
    const bool isRegex = needle.size() >= 2 && needle.startsWith(QChar(u'/')) && needle.endsWith(QChar(u'/'));
    if (isRegex) {
        const QRegularExpression re(needle.mid(1, needle.size() - 2), QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid()) {
            m_findCount->setText(tr("invalid regex"));
            return;
        }
        int count = 0;
        QRegularExpressionMatchIterator it = re.globalMatch(plain);
        while (it.hasNext()) {
            it.next();
            ++count;
        }
        m_findCount->setText(tr("%1 found").arg(count));
        return;
    }
    m_findCount->setText(tr("%1 found").arg(plain.count(needle)));
}

bool MonitorView::findText(const QString &needle, bool forward)
{
    const QString t = needle.trimmed();
    if (t.size() >= 2 && t.startsWith(QChar(u'/')) && t.endsWith(QChar(u'/'))) {
        const QRegularExpression re(t.mid(1, t.size() - 2), QRegularExpression::CaseInsensitiveOption);
        if (!re.isValid())
            return false;
        return m_text->find(re, forward ? QTextDocument::FindFlags() : QTextDocument::FindBackward);
    }
    return forward ? m_text->find(needle) : m_text->find(needle, QTextDocument::FindBackward);
}

void MonitorView::onFindNext()
{
    const QString needle = m_findEdit->text();
    if (needle.isEmpty())
        return;
    // Wrap to the top when the cursor is already at the end.
    if (!findText(needle, true)) {
        m_text->moveCursor(QTextCursor::Start);
        findText(needle, true);
    }
}

void MonitorView::onFindPrev()
{
    const QString needle = m_findEdit->text();
    if (needle.isEmpty())
        return;
    if (!findText(needle, false)) {
        m_text->moveCursor(QTextCursor::End);
        findText(needle, false);
    }
}

void MonitorView::applyFilterText(const QString &text)
{
    const QString t = text.trimmed();
    m_filterIsRegex = t.size() >= 2 && t.startsWith(QChar(u'/')) && t.endsWith(QChar(u'/'));
    if (m_filterIsRegex) {
        m_filterRe = QRegularExpression(t.mid(1, t.size() - 2), QRegularExpression::CaseInsensitiveOption);
        m_filterLower.clear();
        // Invalid regex shows everything (passesFilter) but the field turns red
        // and explains why, so a typo is never silently ignored.
        if (m_filterRe.isValid()) {
            m_filterEdit->setStyleSheet(QString());
            m_filterEdit->setToolTip(tr("Filter (text or /regex/)"));
        } else {
            // Self-contained fg/bg pair: readable on light and dark themes alike.
            m_filterEdit->setStyleSheet(QStringLiteral("background: #f8d7da; color: #842029;"));
            m_filterEdit->setToolTip(tr("Invalid regex: %1").arg(m_filterRe.errorString()));
        }
    } else {
        m_filterLower = t.toLower();
        m_filterEdit->setStyleSheet(QString());
        m_filterEdit->setToolTip(tr("Filter (text or /regex/)"));
    }
}

bool MonitorView::passesFilter(const TrafficEntry &e) const
{
    if (m_filterIsRegex) {
        if (!m_filterRe.isValid())
            return true;
        // Match against ASCII rendering (binary protocols filtered by hex text).
        return QString::fromLatin1(e.payload).contains(m_filterRe)
            || HexCodec::toSpacedHex(e.payload).contains(m_filterRe);
    }
    if (m_filterLower.isEmpty())
        return true;
    return QString::fromLatin1(e.payload).toLower().contains(m_filterLower)
        || HexCodec::toSpacedHex(e.payload).toLower().contains(m_filterLower);
}

} // namespace ioview


// SPDX-License-Identifier: MPL-2.0
// IOViewPro — capture trigger engine implementation.
#include "core/CaptureTrigger.h"

#include "core/CaptureFile.h"
#include "utils/HexCodec.h"

#include <QFileInfo>
#include <QJsonObject>

namespace ioview {

namespace {
constexpr int kMaxHistory = 20000;

QString resolveOutputPath(const QString &pattern, int sequence)
{
    if (pattern.contains(QStringLiteral("%d")))
        return QString(pattern).replace(QStringLiteral("%d"), QString::number(sequence));
    if (!QFileInfo::exists(pattern))
        return pattern;
    // Keep every capture: insert -N before the extension until unused.
    const QFileInfo info(pattern);
    const QString base = info.absolutePath() + QChar(u'/') + info.completeBaseName();
    QString candidate = pattern;
    for (int i = 1; QFileInfo::exists(candidate); ++i)
        candidate = QStringLiteral("%1-%2.%3").arg(base).arg(i).arg(info.suffix());
    return candidate;
}
} // namespace

QJsonArray captureRulesToJson(const QVector<CaptureTriggerRule> &rules)
{
    QJsonArray arr;
    for (const CaptureTriggerRule &r : rules) {
        QJsonObject o;
        o.insert(QStringLiteral("pattern"), r.pattern);
        o.insert(QStringLiteral("regex"), r.useRegex);
        o.insert(QStringLiteral("caseSensitive"), r.caseSensitive);
        o.insert(QStringLiteral("pre"), r.preEntries);
        o.insert(QStringLiteral("post"), r.postEntries);
        o.insert(QStringLiteral("path"), r.outputPath);
        o.insert(QStringLiteral("direction"), r.direction == Direction::Tx ? QStringLiteral("tx") : QStringLiteral("rx"));
        arr.append(o);
    }
    return arr;
}

QVector<CaptureTriggerRule> captureRulesFromJson(const QJsonArray &arr)
{
    QVector<CaptureTriggerRule> rules;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        CaptureTriggerRule r;
        r.pattern = o.value(QStringLiteral("pattern")).toString();
        if (r.pattern.isEmpty())
            continue;
        r.useRegex = o.value(QStringLiteral("regex")).toBool(false);
        r.caseSensitive = o.value(QStringLiteral("caseSensitive")).toBool(false);
        r.preEntries = qBound(0, o.value(QStringLiteral("pre")).toInt(10), 10000);
        r.postEntries = qBound(0, o.value(QStringLiteral("post")).toInt(10), 10000);
        r.outputPath = o.value(QStringLiteral("path")).toString();
        r.direction = o.value(QStringLiteral("direction")).toString().compare(QStringLiteral("tx"), Qt::CaseInsensitive) == 0
            ? Direction::Tx
            : Direction::Rx;
        rules.append(r);
    }
    return rules;
}

void CaptureTriggerEngine::setRules(QVector<CaptureTriggerRule> rules)
{
    m_rules.clear();
    m_rules.reserve(rules.size());
    for (CaptureTriggerRule &r : rules) {
        RuleState state;
        state.rule = r;
        if (r.useRegex) {
            state.regex = QRegularExpression(r.pattern, r.caseSensitive ? QRegularExpression::NoPatternOption
                                                                         : QRegularExpression::CaseInsensitiveOption);
            state.regexValid = state.regex.isValid();
        }
        m_rules.append(std::move(state));
    }
}

void CaptureTriggerEngine::reset()
{
    m_history.clear();
    for (RuleState &state : m_rules) {
        state.postRemaining = -1;
        state.window.clear();
    }
}

bool CaptureTriggerEngine::matches(const RuleState &state, const TrafficEntry &entry) const
{
    const CaptureTriggerRule &rule = state.rule;
    if (entry.direction != rule.direction)
        return false;
    const QString text = QString::fromLatin1(entry.payload);
    const QString hex = HexCodec::toSpacedHex(entry.payload);
    if (rule.useRegex) {
        if (!state.regexValid)
            return false;
        return text.contains(state.regex) || hex.contains(state.regex);
    }
    if (rule.caseSensitive)
        return text.contains(rule.pattern) || hex.contains(rule.pattern);
    const QString needle = rule.pattern.toLower();
    return text.toLower().contains(needle) || hex.toLower().contains(needle);
}

void CaptureTriggerEngine::fire(RuleState &state)
{
    const QString path = resolveOutputPath(state.rule.outputPath, ++state.sequence);
    QString error;
    const bool ok = writeCaptureFile(path, state.window, &error);
    if (m_callback)
        m_callback(ok ? path : QString(), ok ? QString() : error);
    if (ok)
        ++m_written;
    state.window.clear();
    state.postRemaining = -1;
}

void CaptureTriggerEngine::feed(const TrafficEntry &entry)
{
    for (RuleState &state : m_rules) {
        if (state.postRemaining >= 0) {
            // Inside a post window: collect, count down, fire at zero.
            state.window.append(entry);
            if (--state.postRemaining == 0)
                fire(state);
            continue;
        }
        if (matches(state, entry)) {
            const CaptureTriggerRule &rule = state.rule;
            state.window.clear();
            const int take = qMin<int>(rule.preEntries, static_cast<int>(m_history.size()));
            for (int i = static_cast<int>(m_history.size()) - take; i < static_cast<int>(m_history.size()); ++i)
                state.window.append(m_history[i]);
            state.window.append(entry); // the match itself
            state.postRemaining = rule.postEntries;
            if (state.postRemaining == 0)
                fire(state);
        }
    }
    m_history.push_back(entry);
    if (static_cast<int>(m_history.size()) > kMaxHistory)
        m_history.pop_front();
}

} // namespace ioview

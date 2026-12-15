// SPDX-License-Identifier: MPL-2.0
// IOViewPro — capture triggers: pattern match -> save a window of traffic.
//
// A rule watches the entry stream; when an entry matches (text, /regex/ or
// hex like the monitor filter), the engine writes the last `preEntries`
// entries plus the following `postEntries` to a binary capture file.
#pragma once

#include "core/TrafficEntry.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QString>
#include <QVector>

#include <deque>
#include <functional>

namespace ioview {

struct CaptureTriggerRule {
    QString pattern;            ///< Text or /regex/ needle (same syntax as the monitor filter).
    bool useRegex = false;
    bool caseSensitive = false;
    int preEntries = 10;        ///< Entries of context before the match.
    int postEntries = 10;       ///< Entries of context after the match.
    QString outputPath;         ///< Capture file; "%d" is replaced by the sequence number.
    Direction direction = Direction::Rx; ///< Only entries with this direction can match.
};

/// Serialize rules for persistence (SettingsStore JSON).
QJsonArray captureRulesToJson(const QVector<CaptureTriggerRule> &rules);
/// Inverse of captureRulesToJson; malformed entries are skipped.
QVector<CaptureTriggerRule> captureRulesFromJson(const QJsonArray &arr);

/// Stateful matcher fed entry by entry (GUI thread; the owner calls feed()).
class CaptureTriggerEngine {
public:
    /// Called after each written capture (path) or failure (error non-empty).
    using Callback = std::function<void(const QString &path, const QString &error)>;

    void setRules(QVector<CaptureTriggerRule> rules);
    void setCallback(Callback callback) { m_callback = std::move(callback); }
    int triggerCount() const { return m_written; }

    /// Feed one entry (either direction; matching uses rule.direction).
    void feed(const TrafficEntry &entry);
    /// Drop history and any half-open window (e.g. on disconnect).
    void reset();

private:
    struct RuleState {
        CaptureTriggerRule rule;
        QRegularExpression regex;
        bool regexValid = true;
        int postRemaining = -1; ///< <0 idle; >=0 entries left in the post window.
        QVector<TrafficEntry> window;
        int sequence = 0;
    };
    bool matches(const RuleState &state, const TrafficEntry &entry) const;
    void fire(RuleState &state);

    QVector<RuleState> m_rules;
    std::deque<TrafficEntry> m_history; ///< Bounded context for pre-windows.
    Callback m_callback;
    int m_written = 0;
};

} // namespace ioview

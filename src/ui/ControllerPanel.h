// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ControllerPanel: user-built control surface from Qt widgets.
//
// The user composes a small dashboard (buttons, toggles, sliders, spin boxes,
// checkboxes, text senders, RX-watch LEDs), gives each control a command
// template ("%v" is replaced by the current value), and the panel transmits
// through Session like the macro table does. Layout persists in settings.
#pragma once

#include "core/TrafficEntry.h"

#include <QJsonArray>
#include <QMap>
#include <QWidget>

class QComboBox;
class QGridLayout;
class QLabel;
class QPushButton;
class QTimer;

namespace ioview {

class Session;
class SettingsStore;

/// One control on the custom controller surface (persisted as JSON).
struct ControllerWidget {
    QString id;        ///< Stable unique id (uuid without braces).
    QString type;      ///< button|toggle|slider|spin|checkbox|lineedit|led
    QString name;      ///< Caption shown above the control.
    QString payload;   ///< Command template ("%v" = value) or LED watch pattern.
    bool isHex = false;
    int ending = 1;    ///< 0=None 1=LF 2=CR 3=CRLF (sendable widgets only).
    int minValue = 0;
    int maxValue = 100;
    int value = 0;     ///< Last value (slider/spin/toggle/checkbox).
    bool checked = false;
};

class ControllerPanel : public QWidget {
    Q_OBJECT
public:
    explicit ControllerPanel(Session *session, SettingsStore *store, QWidget *parent = nullptr);

    int widgetCount() const { return m_widgets.size(); }
    QVector<ControllerWidget> widgets() const { return m_widgets; }

    /// Append a widget definition (used by tests and the Add dialog flow).
    bool addWidget(const ControllerWidget &widget);
    void clearWidgets();

    /// Invoke a widget by id or (case-insensitive) name, as MCP does.
    /// Toggles accept 1/0/true/false/on/off (empty flips); sliders/spins
    /// require a numeric value; buttons ignore the value; LEDs cannot be
    /// invoked. Sets *error and returns false on failure.
    bool activateWidget(const QString &idOrName, const QString &valueText, QString *error = nullptr);

public slots:
    void onEntries(const QVector<TrafficEntry> &entries);

signals:
    void transmitError(const QString &message);

private slots:
    void onAddClicked();
    void onEditClicked(const QString &id);
    void onDeleteClicked(const QString &id);

private:
    void rebuild();
    void persist() const;
    void sendFor(const ControllerWidget &widget, const QString &valueText);
    void flashLed(const QString &id);
    static QString typeLabel(const QString &type);
    static QString newId();

    Session *m_session = nullptr;
    SettingsStore *m_store = nullptr;
    QComboBox *m_typeBox = nullptr;
    QWidget *m_canvas = nullptr;
    QGridLayout *m_grid = nullptr;
    QVector<ControllerWidget> m_widgets;
    QMap<QString, QLabel *> m_ledDots;
    QMap<QString, QTimer *> m_ledTimers;
};

} // namespace ioview

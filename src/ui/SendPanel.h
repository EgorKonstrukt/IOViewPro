// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SendPanel: single-shot + loop + macro transmitter.
#pragma once

#include "core/SettingsStore.h" // for Macro

#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTimer;

namespace ioview {

class Session;

/// Transmit controls: ASCII/HEX encoder, line endings, history, loop timer,
/// 8-slot macro table and file sending. Emits bytes via Session::send() so
/// every transmission is buffered and logged like RX traffic.
class SendPanel : public QWidget {
    Q_OBJECT
public:
    explicit SendPanel(Session *session, QWidget *parent = nullptr);

    void setMacros(const QVector<Macro> &macros);
    QVector<Macro> macros() const;

signals:
    void transmitError(const QString &message);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onSend();
    void onLoopToggled(bool on);
    void onLoopTimeout();
    void onSendFile();
    void onMacroCellChanged(int row, int col);
    void onMacroDoubleClicked(int row, int col);
    void focusInput();

private:
    QByteArray buildPayload(QString *error) const;

    Session *m_session = nullptr;
    QComboBox *m_formatBox = nullptr; ///< ASCII | HEX.
    QComboBox *m_endingBox = nullptr; ///< None | LF | CR | CRLF.
    QLineEdit *m_input = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QCheckBox *m_loopCheck = nullptr;
    QSpinBox *m_loopSpin = nullptr; ///< ms.
    QTableWidget *m_macroTable = nullptr;
    QTimer *m_loopTimer = nullptr;
    QStringList m_history;
    int m_historyPos = -1;
};

} // namespace ioview

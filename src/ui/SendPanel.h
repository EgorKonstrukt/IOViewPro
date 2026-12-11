// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SendPanel: single-shot + loop + macro transmitter.
#pragma once

#include "core/SettingsStore.h" // for Macro

#include <QFile>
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

    /// Start streaming a file in the background (time-sliced chunks, the UI
    /// stays responsive at any baud rate). Returns false with transmitError
    /// emitted when the file cannot be opened or no session is configured.
    bool startFileTransfer(const QString &path);
    void cancelFileTransfer();
    bool isFileTransferActive() const { return m_file.isOpen(); }

signals:
    void transmitError(const QString &message);
    void fileTransferProgress(qint64 sent, qint64 total);
    void fileTransferFinished(bool ok, qint64 sent);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onSend();
    void onLoopToggled(bool on);
    void onLoopTimeout();
    void onSendFile();
    void onFileTimerTimeout();
    void onMacroCellChanged(int row, int col);
    void onMacroDoubleClicked(int row, int col);
    void focusInput();

private:
    QByteArray buildPayload(QString *error) const;
    void finishFileTransfer(bool ok);

    Session *m_session = nullptr;
    QComboBox *m_formatBox = nullptr; ///< ASCII | HEX.
    QComboBox *m_endingBox = nullptr; ///< None | LF | CR | CRLF.
    QLineEdit *m_input = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QCheckBox *m_loopCheck = nullptr;
    QSpinBox *m_loopSpin = nullptr; ///< ms.
    QTableWidget *m_macroTable = nullptr;
    QPushButton *m_fileBtn = nullptr;
    QTimer *m_loopTimer = nullptr;
    QTimer *m_fileTimer = nullptr;
    QFile m_file;
    qint64 m_fileSent = 0;
    qint64 m_fileTotal = 0;
    QStringList m_history;
    int m_historyPos = -1;
    QString m_historyStash; ///< In-progress input preserved while browsing history.
};

} // namespace ioview

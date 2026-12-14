// SPDX-License-Identifier: MPL-2.0
// IOViewPro — EspPanel: ESP8266/ESP32 utilities (bootloader sync, chip info,
// firmware flashing) over a dedicated serial backend.
#pragma once

#include <QWidget>

#include <atomic>
#include <functional>
#include <thread>

class QComboBox;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QLabel;

namespace ioview {

class EspSerialTransport;

class EspPanel : public QWidget {
    Q_OBJECT
public:
    explicit EspPanel(QWidget *parent = nullptr);
    ~EspPanel() override;

private:
    void setBusy(bool busy);
    void setStatus(const QString &text);
    /// Run `work` on the worker thread; UI stays responsive.
    void runWorker(const std::function<void()> &work);
    void finishOnUi(const QString &message, bool ok);
    /// Loader sync at the current transport baud (worker thread only).
    bool syncLoader(QString *error);
    /// Open the port at 115200 and pulse DTR/RTS into download mode.
    bool enterBootloader(QString *error);

    EspSerialTransport *m_transport = nullptr;
    std::thread m_worker;
    std::atomic<bool> m_busy{false};
    QString m_activePort; ///< Snapshot taken on the GUI thread before dispatch.

    QLineEdit *m_portEdit = nullptr;
    QComboBox *m_baudBox = nullptr;
    QPushButton *m_bootBtn = nullptr;
    QPushButton *m_infoBtn = nullptr;
    QLineEdit *m_fileEdit = nullptr;
    QLineEdit *m_offsetEdit = nullptr;
    QPushButton *m_flashBtn = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
};

} // namespace ioview

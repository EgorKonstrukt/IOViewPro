// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ProgrammerPanel: SPI flash operations over FTDI MPSSE (libusb).
#pragma once

#include <QWidget>

#include <atomic>
#include <functional>
#include <thread>

class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

namespace ioview {

class AbstractPort;
class BytePipeTransport;

class ProgrammerPanel : public QWidget {
    Q_OBJECT
public:
    explicit ProgrammerPanel(QWidget *parent = nullptr);
    ~ProgrammerPanel() override;

private:
    void snapshotIdentity();
    void setBusy(bool busy);
    void setStatus(const QString &text);
    void finishOnUi(const QString &message, bool ok);
    void runWorker(const std::function<void()> &work);
    /// Open the FTDI device and enter MPSSE mode (worker thread).
    bool connectDevice(QString *error);
    /// SpiFlashProgrammer over the attached transport (worker thread).
    bool withProgrammer(const std::function<bool(class SpiFlashProgrammer &, QString *)> &op, QString *error);

    BytePipeTransport *m_pipe = nullptr;
    AbstractPort *m_backend = nullptr; // owned via QObject parentage
    std::thread m_worker;
    std::atomic<bool> m_busy{false};
    int m_activeVid = 0x0403; ///< Snapshots taken on the GUI thread before dispatch.
    int m_activePid = 0x6010;
    int m_activeIface = -1;

    QSpinBox *m_vidBox = nullptr;
    QSpinBox *m_pidBox = nullptr;
    QSpinBox *m_ifaceBox = nullptr;
    QPushButton *m_connectBtn = nullptr;
    QPushButton *m_jedecBtn = nullptr;
    QLineEdit *m_fileEdit = nullptr;
    QLineEdit *m_offsetEdit = nullptr;
    QPushButton *m_flashBtn = nullptr;
    QPushButton *m_readBtn = nullptr;
    QLineEdit *m_readLenEdit = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_status = nullptr;
};

} // namespace ioview

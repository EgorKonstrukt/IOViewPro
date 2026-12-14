// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SendPanel implementation.
#include "ui/SendPanel.h"

#include "core/Session.h"
#include "core/SettingsStore.h"
#include "ui/IconLoader.h"
#include "utils/HexCodec.h"

#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace ioview {

SendPanel::SendPanel(Session *session, QWidget *parent)
    : QWidget(parent)
    , m_session(session)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    auto *row = new QHBoxLayout();
    m_formatBox = new QComboBox(this);
    m_formatBox->addItems({tr("ASCII"), tr("HEX")});
    m_formatBox->setToolTip(tr("ASCII understands \\r \\n \\t \\\\ \\xNN. HEX accepts 48 65 / 0x48…"));
    m_endingBox = new QComboBox(this);
    m_endingBox->addItems({tr("None"), tr("LF"), tr("CR"), tr("CRLF")});
    m_endingBox->setCurrentIndex(0);
    m_endingBox->setToolTip(tr("Line ending appended after encoding"));
    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(tr("Type bytes to send, Enter = send (Up/Down = history)"));
    m_input->setClearButtonEnabled(true);
    m_sendBtn = new QPushButton(tr("Send"), this);
    m_sendBtn->setIcon(IconLoader::icon(QStringLiteral("send")));
    m_sendBtn->setDefault(true);
    connect(m_sendBtn, &QPushButton::clicked, this, &SendPanel::onSend);
    connect(m_input, &QLineEdit::returnPressed, this, &SendPanel::onSend);
    // History on Up/Down via event filter on the line edit.
    m_input->installEventFilter(this);

    row->addWidget(m_formatBox);
    row->addWidget(m_endingBox);
    row->addWidget(m_input, 1);
    row->addWidget(m_sendBtn);
    root->addLayout(row);

    auto *row2 = new QHBoxLayout();
    m_loopCheck = new QCheckBox(tr("Loop every"), this);
    m_loopSpin = new QSpinBox(this);
    m_loopSpin->setRange(10, 60000);
    m_loopSpin->setValue(1000);
    m_loopSpin->setSuffix(tr(" ms"));
    connect(m_loopCheck, &QCheckBox::toggled, this, &SendPanel::onLoopToggled);
    m_fileBtn = new QPushButton(tr("Send file…"), this);
    m_fileBtn->setIcon(IconLoader::icon(QStringLiteral("folder-open")));
    m_fileBtn->setToolTip(tr("Stream a file in the background — click again during transfer to cancel"));
    connect(m_fileBtn, &QPushButton::clicked, this, &SendPanel::onSendFile);
    row2->addWidget(m_loopCheck);
    row2->addWidget(m_loopSpin);
    row2->addStretch(1);
    row2->addWidget(m_fileBtn);
    root->addLayout(row2);

    m_macroTable = new QTableWidget(8, 3, this);
    m_macroTable->setHorizontalHeaderLabels({tr("Macro"), tr("Payload"), tr("HEX")});
    m_macroTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_macroTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_macroTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_macroTable->verticalHeader()->setVisible(false);
    // Row double-click transmits the macro. Connected once here: connecting in
    // setMacros() would stack a duplicate handler on every reload.
    connect(m_macroTable, &QTableWidget::cellDoubleClicked, this, &SendPanel::onMacroDoubleClicked);
    root->addWidget(m_macroTable, 1);

    m_loopTimer = new QTimer(this);
    connect(m_loopTimer, &QTimer::timeout, this, &SendPanel::onLoopTimeout);
    connect(m_loopSpin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this, [this](int ms) {
        if (m_loopTimer->isActive())
            m_loopTimer->start(ms);
    });
    m_fileTimer = new QTimer(this);
    m_fileTimer->setInterval(10);
    connect(m_fileTimer, &QTimer::timeout, this, &SendPanel::onFileTimerTimeout);
    if (m_session) {
        connect(m_session, &Session::connectionChanged, this, [this](bool open) {
            if (!open)
                cancelFileTransfer();
        });
    }
    // Ctrl+1…8 fire macro slots, matching the user guide.
    for (int i = 0; i < 8; ++i) {
        auto *sc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)), this);
        connect(sc, &QShortcut::activated, this, [this, i] { onMacroDoubleClicked(i, 0); });
    }
}

bool SendPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_input && event->type() == QEvent::KeyPress) {
        const auto *ke = static_cast<QKeyEvent *>(event);
        // History is newest-first (push_front on send): Up walks to older
        // entries, Down walks back toward the in-progress draft.
        if (ke->key() == Qt::Key_Up && !m_history.isEmpty()) {
            if (m_historyPos < 0) {
                m_historyStash = m_input->text();
                m_historyPos = 0;
            } else {
                m_historyPos = qMin(m_history.size() - 1, m_historyPos + 1);
            }
            m_input->setText(m_history.value(m_historyPos));
            m_input->setCursorPosition(m_input->text().size());
            return true;
        }
        if (ke->key() == Qt::Key_Down && m_historyPos >= 0) {
            if (m_historyPos > 0) {
                --m_historyPos;
                m_input->setText(m_history.value(m_historyPos));
            } else {
                m_historyPos = -1;
                m_input->setText(m_historyStash);
            }
            m_input->setCursorPosition(m_input->text().size());
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

QByteArray SendPanel::buildPayload(QString *error) const
{
    const bool hex = (m_formatBox->currentIndex() == 1);
    const QString raw = m_input->text();
    QByteArray payload;
    if (hex) {
        const HexParseResult r = HexCodec::parse(raw);
        if (!r.ok) {
            if (error)
                *error = r.error;
            return {};
        }
        payload = r.bytes;
    } else {
        payload = HexCodec::fromEscapedAscii(raw);
    }
    switch (m_endingBox->currentIndex()) {
    case 1:
        payload += '\n';
        break;
    case 2:
        payload += '\r';
        break;
    case 3:
        payload += "\r\n";
        break;
    default:
        break;
    }
    return payload;
}

void SendPanel::onSend()
{
    QString error;
    const QByteArray payload = buildPayload(&error);
    if (!error.isEmpty()) {
        emit transmitError(error);
        return;
    }
    if (payload.isEmpty())
        return;
    if (!m_session || !m_session->send(payload)) {
        emit transmitError(tr("Not connected — payload not sent."));
        return;
    }
    m_history.push_front(m_input->text());
    if (m_history.size() > 100)
        m_history.pop_back();
    m_historyPos = -1;
}

void SendPanel::onLoopToggled(bool on)
{
    if (on) {
        if (!m_session || !m_session->isOpen()) {
            m_loopCheck->setChecked(false);
            emit transmitError(tr("Connect first — loop not started."));
            return;
        }
        m_loopTimer->start(m_loopSpin->value());
    } else {
        m_loopTimer->stop();
    }
}

void SendPanel::onLoopTimeout()
{
    QString error;
    const QByteArray payload = buildPayload(&error);
    if (!error.isEmpty()) {
        m_loopTimer->stop();
        m_loopCheck->setChecked(false);
        emit transmitError(error);
        return;
    }
    if (!payload.isEmpty() && m_session) {
        if (!m_session->send(payload)) {
            // Connection dropped mid-loop — stop timer and emit error instead of firing silently forever
            m_loopTimer->stop();
            m_loopCheck->setChecked(false);
            emit transmitError(tr("Send failed — connection dropped?"));
        }
    }
}

} // namespace ioview


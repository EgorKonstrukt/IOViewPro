// SPDX-License-Identifier: MPL-2.0
// IOViewPro — ControllerPanel UI surface: rebuild from definitions, LED watch.
#include "ui/ControllerPanel.h"
#include "ui/Palette.h"

#include <QCheckBox>
#include <QDial>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

namespace ioview {

void ControllerPanel::rebuild()
{
    m_ledDots.clear();
    m_ledTimers.clear();
    while (QLayoutItem *item = m_grid->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    if (m_widgets.isEmpty()) {
        auto *empty = new QLabel(tr("No controls yet — pick a type above and press Add to build your own controller."), m_canvas);
        empty->setWordWrap(true);
        empty->setStyleSheet(QStringLiteral("color: %1;").arg(palette::kMutedText.name()));
        m_grid->addWidget(empty, 0, 0, 1, 2);
        return;
    }

    for (int i = 0; i < m_widgets.size(); ++i) {
        const ControllerWidget w = m_widgets.at(i);
        auto *box = new QGroupBox(w.name.isEmpty() ? typeLabel(w.type) : w.name, m_canvas);
        auto *layout = new QVBoxLayout(box);

        auto *head = new QHBoxLayout();
        auto *kind = new QLabel(typeLabel(w.type), box);
        kind->setStyleSheet(QStringLiteral("color: %1;").arg(palette::kMutedText.name()));
        head->addWidget(kind);
        head->addStretch(1);
        auto *editBtn = new QPushButton(tr("Edit"), box);
        auto *delBtn = new QPushButton(tr("Delete"), box);
        connect(editBtn, &QPushButton::clicked, this, [this, id = w.id] { onEditClicked(id); });
        connect(delBtn, &QPushButton::clicked, this, [this, id = w.id] { onDeleteClicked(id); });
        head->addWidget(editBtn);
        head->addWidget(delBtn);
        layout->addLayout(head);

        const QString id = w.id;
        if (w.type == QStringLiteral("button")) {
            auto *btn = new QPushButton(w.name.isEmpty() ? tr("Send") : w.name, box);
            connect(btn, &QPushButton::clicked, this, [this, w] { sendFor(w, QStringLiteral("1")); });
            layout->addWidget(btn);
        } else if (w.type == QStringLiteral("toggle")) {
            auto *btn = new QPushButton(w.name.isEmpty() ? tr("Toggle") : w.name, box);
            btn->setCheckable(true);
            btn->setChecked(w.checked);
            connect(btn, &QPushButton::toggled, this, [this, id, w](bool on) {
                for (ControllerWidget &m : m_widgets)
                    if (m.id == id)
                        m.checked = on;
                persist();
                sendFor(w, on ? QStringLiteral("1") : QStringLiteral("0"));
            });
            layout->addWidget(btn);
        } else if (w.type == QStringLiteral("slider")) {
            auto *slider = new QSlider(Qt::Horizontal, box);
            slider->setRange(w.minValue, w.maxValue);
            slider->setValue(w.value);
            connect(slider, &QSlider::valueChanged, this, [this, id](int v) {
                for (ControllerWidget &m : m_widgets)
                    if (m.id == id)
                        m.value = v;
            });
            connect(slider, &QSlider::sliderReleased, this, [this, slider, w] {
                persist();
                sendFor(w, QString::number(slider->value()));
            });
            layout->addWidget(slider);
        } else if (w.type == QStringLiteral("dial")) {
            auto *dial = new QDial(box);
            dial->setRange(w.minValue, w.maxValue);
            dial->setValue(w.value);
            dial->setWrapping(false);
            dial->setNotchesVisible(true);
            connect(dial, &QDial::valueChanged, this, [this, id](int v) {
                for (ControllerWidget &m : m_widgets)
                    if (m.id == id)
                        m.value = v;
            });
            connect(dial, &QDial::sliderReleased, this, [this, dial, w] {
                persist();
                sendFor(w, QString::number(dial->value()));
            });
            layout->addWidget(dial);
        } else if (w.type == QStringLiteral("spin")) {
            auto *spin = new QSpinBox(box);
            spin->setRange(w.minValue, w.maxValue);
            spin->setValue(w.value);
            // Coalesce rapid steps: spinning floods the device with one
            // command per tick otherwise. Send the settled value ~120 ms
            // after the last change.
            auto *spinTimer = new QTimer(spin);
            spinTimer->setSingleShot(true);
            spinTimer->setInterval(120);
            connect(spinTimer, &QTimer::timeout, this, [this, spin, w] { sendFor(w, QString::number(spin->value())); });
            connect(spin, static_cast<void (QSpinBox::*)(int)>(&QSpinBox::valueChanged), this,
                    [this, id, spinTimer](int v) {
                        for (ControllerWidget &m : m_widgets)
                            if (m.id == id)
                                m.value = v;
                        persist();
                        spinTimer->start();
                    });
            layout->addWidget(spin);
        } else if (w.type == QStringLiteral("checkbox")) {
            auto *check = new QCheckBox(w.name.isEmpty() ? tr("On") : w.name, box);
            check->setChecked(w.checked);
            connect(check, &QCheckBox::toggled, this, [this, id, w](bool on) {
                for (ControllerWidget &m : m_widgets)
                    if (m.id == id)
                        m.checked = on;
                persist();
                sendFor(w, on ? QStringLiteral("1") : QStringLiteral("0"));
            });
            layout->addWidget(check);
        } else if (w.type == QStringLiteral("lineedit")) {
            auto *row = new QHBoxLayout();
            auto *edit = new QLineEdit(box);
            edit->setPlaceholderText(tr("Text to send (%v = this text)"));
            auto *sendBtn = new QPushButton(tr("Send"), box);
            connect(sendBtn, &QPushButton::clicked, this, [this, w, edit] { sendFor(w, edit->text()); });
            connect(edit, &QLineEdit::returnPressed, this, [this, w, edit] { sendFor(w, edit->text()); });
            row->addWidget(edit, 1);
            row->addWidget(sendBtn);
            layout->addLayout(row);
        } else if (w.type == QStringLiteral("led")) {
            auto *dot = new QLabel(QStringLiteral("●"), box);
            dot->setStyleSheet(QStringLiteral("color: %1; font-size: 20px;").arg(palette::kLedOff.name()));
            layout->addWidget(dot);
            auto *timer = new QTimer(box);
            timer->setSingleShot(true);
            connect(timer, &QTimer::timeout, this, [dot] { dot->setStyleSheet(QStringLiteral("color: %1; font-size: 20px;").arg(palette::kLedOff.name())); });
            m_ledDots.insert(id, dot);
            m_ledTimers.insert(id, timer);
        }

        m_grid->addWidget(box, i / 2, i % 2);
    }
}

void ControllerPanel::flashLed(const QString &id)
{
    QLabel *dot = m_ledDots.value(id);
    if (!dot)
        return;
    dot->setStyleSheet(QStringLiteral("color: %1; font-size: 20px;").arg(palette::kLedOn.name()));
    if (QTimer *timer = m_ledTimers.value(id))
        timer->start(700);
}

void ControllerPanel::onEntries(const QVector<TrafficEntry> &entries)
{
    for (const ControllerWidget &w : m_widgets) {
        if (w.type != QStringLiteral("led") || w.payload.isEmpty())
            continue;
        for (const TrafficEntry &e : entries) {
            if (QString::fromLatin1(e.payload).contains(w.payload)) {
                flashLed(w.id);
                break;
            }
        }
    }
}

} // namespace ioview


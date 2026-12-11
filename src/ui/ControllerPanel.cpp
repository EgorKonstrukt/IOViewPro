// SPDX-License-Identifier: MPL-2.0
#include "ui/ControllerPanel.h"

#include "core/Session.h"
#include "core/SettingsStore.h"
#include "utils/HexCodec.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QDial>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

namespace ioview {
namespace {

QJsonObject widgetToJson(const ControllerWidget &w)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("id"), w.id);
    obj.insert(QStringLiteral("type"), w.type);
    obj.insert(QStringLiteral("name"), w.name);
    obj.insert(QStringLiteral("payload"), w.payload);
    obj.insert(QStringLiteral("isHex"), w.isHex);
    obj.insert(QStringLiteral("ending"), w.ending);
    obj.insert(QStringLiteral("minValue"), w.minValue);
    obj.insert(QStringLiteral("maxValue"), w.maxValue);
    obj.insert(QStringLiteral("value"), w.value);
    obj.insert(QStringLiteral("checked"), w.checked);
    return obj;
}

ControllerWidget widgetFromJson(const QJsonObject &obj)
{
    ControllerWidget w;
    w.id = obj.value(QStringLiteral("id")).toString();
    w.type = obj.value(QStringLiteral("type")).toString();
    w.name = obj.value(QStringLiteral("name")).toString();
    w.payload = obj.value(QStringLiteral("payload")).toString();
    w.isHex = obj.value(QStringLiteral("isHex")).toBool(false);
    w.ending = qBound(0, obj.value(QStringLiteral("ending")).toInt(1), 3);
    w.minValue = obj.value(QStringLiteral("minValue")).toInt(0);
    w.maxValue = obj.value(QStringLiteral("maxValue")).toInt(100);
    w.value = obj.value(QStringLiteral("value")).toInt(0);
    w.checked = obj.value(QStringLiteral("checked")).toBool(false);
    return w;
}

bool isSendableType(const QString &type)
{
    return type != QStringLiteral("led");
}

/// Modal editor for one controller widget definition.
class WidgetEditor : public QDialog {
public:
    explicit WidgetEditor(const ControllerWidget &initial, QWidget *parent = nullptr)
        : QDialog(parent)
        , m_initial(initial)
    {
        setWindowTitle(tr("Controller widget"));
        auto *form = new QFormLayout(this);

        m_nameEdit = new QLineEdit(initial.name, this);
        form->addRow(tr("Name"), m_nameEdit);

        auto *typeLabel = new QLabel(initial.type, this);
        form->addRow(tr("Type"), typeLabel);

        m_payloadEdit = new QLineEdit(initial.payload, this);
        m_payloadEdit->setPlaceholderText(
            initial.type == QStringLiteral("led")
                ? tr("RX text pattern that lights the LED")
                : tr("Command template, %v = value (e.g. SPEED=%v\\r\\n)"));
        form->addRow(initial.type == QStringLiteral("led") ? tr("Watch pattern") : tr("Command"),
                     m_payloadEdit);

        m_formatBox = new QComboBox(this);
        m_formatBox->addItems({tr("ASCII"), tr("HEX")});
        m_formatBox->setCurrentIndex(initial.isHex ? 1 : 0);
        form->addRow(tr("Encoding"), m_formatBox);

        m_endingBox = new QComboBox(this);
        m_endingBox->addItems({tr("None"), tr("LF"), tr("CR"), tr("CRLF")});
        m_endingBox->setCurrentIndex(initial.ending);
        form->addRow(tr("Line ending"), m_endingBox);

        const bool ranged = initial.type == QStringLiteral("slider") || initial.type == QStringLiteral("spin")
            || initial.type == QStringLiteral("dial");
        m_minSpin = new QSpinBox(this);
        m_minSpin->setRange(-100000, 100000);
        m_minSpin->setValue(initial.minValue);
        m_minSpin->setEnabled(ranged);
        form->addRow(tr("Minimum"), m_minSpin);

        m_maxSpin = new QSpinBox(this);
        m_maxSpin->setRange(-100000, 100000);
        m_maxSpin->setValue(initial.maxValue);
        m_maxSpin->setEnabled(ranged);
        form->addRow(tr("Maximum"), m_maxSpin);

        m_valueSpin = new QSpinBox(this);
        m_valueSpin->setRange(-100000, 100000);
        m_valueSpin->setValue(initial.value);
        m_valueSpin->setEnabled(ranged);
        form->addRow(tr("Initial value"), m_valueSpin);

        const bool led = initial.type == QStringLiteral("led");
        m_formatBox->setEnabled(!led);
        m_endingBox->setEnabled(!led);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        form->addRow(buttons);
    }

    ControllerWidget result() const
    {
        ControllerWidget w = m_initial;
        w.name = m_nameEdit->text().trimmed();
        w.payload = m_payloadEdit->text();
        w.isHex = m_formatBox->currentIndex() == 1;
        w.ending = m_endingBox->currentIndex();
        w.minValue = m_minSpin->value();
        w.maxValue = qMax(m_minSpin->value(), m_maxSpin->value());
        w.value = qBound(w.minValue, m_valueSpin->value(), w.maxValue);
        return w;
    }

private:
    ControllerWidget m_initial;
    QLineEdit *m_nameEdit = nullptr;
    QLineEdit *m_payloadEdit = nullptr;
    QComboBox *m_formatBox = nullptr;
    QComboBox *m_endingBox = nullptr;
    QSpinBox *m_minSpin = nullptr;
    QSpinBox *m_maxSpin = nullptr;
    QSpinBox *m_valueSpin = nullptr;
};

ControllerWidget defaultWidget(const QString &type)
{
    ControllerWidget w;
    w.type = type;
    w.ending = 1; // LF
    if (type == QStringLiteral("button")) {
        w.name = QStringLiteral("Ping");
        w.payload = QStringLiteral("PING");
    } else if (type == QStringLiteral("toggle")) {
        w.name = QStringLiteral("Power");
        w.payload = QStringLiteral("PWR=%v");
    } else if (type == QStringLiteral("slider")) {
        w.name = QStringLiteral("Speed");
        w.payload = QStringLiteral("SPEED=%v");
        w.minValue = 0;
        w.maxValue = 100;
        w.value = 50;
    } else if (type == QStringLiteral("dial")) {
        w.name = QStringLiteral("Volume");
        w.payload = QStringLiteral("VOL=%v");
        w.minValue = 0;
        w.maxValue = 100;
        w.value = 50;
    } else if (type == QStringLiteral("spin")) {
        w.name = QStringLiteral("Position");
        w.payload = QStringLiteral("POS=%v");
        w.minValue = 0;
        w.maxValue = 100;
        w.value = 0;
    } else if (type == QStringLiteral("checkbox")) {
        w.name = QStringLiteral("Aux");
        w.payload = QStringLiteral("AUX=%v");
    } else if (type == QStringLiteral("lineedit")) {
        w.name = QStringLiteral("Command");
        w.payload = QStringLiteral("%v");
    } else if (type == QStringLiteral("led")) {
        w.name = QStringLiteral("Ready");
        w.payload = QStringLiteral("ready");
    }
    return w;
}

} // namespace

ControllerPanel::ControllerPanel(Session *session, SettingsStore *store, QWidget *parent)
    : QWidget(parent)
    , m_session(session)
    , m_store(store)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);

    auto *bar = new QHBoxLayout();
    m_typeBox = new QComboBox(this);
    m_typeBox->addItem(tr("Push button"), QStringLiteral("button"));
    m_typeBox->addItem(tr("Toggle button"), QStringLiteral("toggle"));
    m_typeBox->addItem(tr("Slider"), QStringLiteral("slider"));
    m_typeBox->addItem(tr("Knob (dial)"), QStringLiteral("dial"));
    m_typeBox->addItem(tr("Spin box"), QStringLiteral("spin"));
    m_typeBox->addItem(tr("Check box"), QStringLiteral("checkbox"));
    m_typeBox->addItem(tr("Text send"), QStringLiteral("lineedit"));
    m_typeBox->addItem(tr("LED indicator"), QStringLiteral("led"));
    m_typeBox->setToolTip(tr("Widget type to add to your controller"));
    bar->addWidget(m_typeBox, 1);
    auto *addBtn = new QPushButton(tr("Add"), this);
    connect(addBtn, &QPushButton::clicked, this, &ControllerPanel::onAddClicked);
    bar->addWidget(addBtn);
    root->addLayout(bar);

    m_canvas = new QWidget(this);
    m_grid = new QGridLayout(m_canvas);
    m_grid->setContentsMargins(2, 2, 2, 2);
    m_grid->setColumnStretch(0, 1);
    m_grid->setColumnStretch(1, 1);
    auto *scroll = new QScrollArea(this);
    scroll->setWidget(m_canvas);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    root->addWidget(scroll, 1);

    auto *hint = new QLabel(tr("Templates: %v = value. ASCII understands \\r \\n \\t \\\\ \\xNN; "
                               "HEX accepts 48 65… Edit/Delete live on each widget."),
                            this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #848d97;"));
    root->addWidget(hint);

    if (m_store) {
        for (const QJsonValue &value : m_store->controllerWidgets()) {
            ControllerWidget w = widgetFromJson(value.toObject());
            if (!w.type.isEmpty())
                m_widgets.append(w);
        }
    }
    rebuild();
}

QString ControllerPanel::typeLabel(const QString &type)
{
    if (type == QStringLiteral("button"))
        return tr("Button");
    if (type == QStringLiteral("toggle"))
        return tr("Toggle");
    if (type == QStringLiteral("slider"))
        return tr("Slider");
    if (type == QStringLiteral("dial"))
        return tr("Knob");
    if (type == QStringLiteral("spin"))
        return tr("Spin");
    if (type == QStringLiteral("checkbox"))
        return tr("Check");
    if (type == QStringLiteral("lineedit"))
        return tr("Text");
    if (type == QStringLiteral("led"))
        return tr("LED");
    return type;
}

QString ControllerPanel::newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool ControllerPanel::addWidget(const ControllerWidget &widget)
{
    ControllerWidget w = widget;
    if (w.id.isEmpty())
        w.id = newId();
    if (w.type.isEmpty())
        return false;
    m_widgets.append(w);
    persist();
    rebuild();
    return true;
}

void ControllerPanel::clearWidgets()
{
    m_widgets.clear();
    persist();
    rebuild();
}

bool ControllerPanel::activateWidget(const QString &idOrName, const QString &valueText, QString *error)
{
    int idx = -1;
    for (int i = 0; i < m_widgets.size() && idx < 0; ++i)
        if (m_widgets.at(i).id == idOrName)
            idx = i;
    for (int i = 0; i < m_widgets.size() && idx < 0; ++i)
        if (m_widgets.at(i).name.compare(idOrName, Qt::CaseInsensitive) == 0)
            idx = i;
    auto failWith = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (idx < 0)
        return failWith(tr("No controller widget '%1'.").arg(idOrName));

    ControllerWidget w = m_widgets.at(idx);
    if (w.type == QStringLiteral("led"))
        return failWith(tr("Controller widget '%1' is an LED indicator and cannot be invoked.").arg(w.name));
    if (!m_session || !m_session->isOpen())
        return failWith(tr("Not connected — controller widget '%1' not sent.").arg(w.name));

    QString sendValue = valueText;
    if (w.type == QStringLiteral("toggle") || w.type == QStringLiteral("checkbox")) {
        const QString v = valueText.trimmed().toLower();
        bool on = false;
        if (v == QStringLiteral("1") || v == QStringLiteral("true") || v == QStringLiteral("on"))
            on = true;
        else if (v == QStringLiteral("0") || v == QStringLiteral("false") || v == QStringLiteral("off"))
            on = false;
        else if (v.isEmpty())
            on = !w.checked;
        else
            return failWith(tr("Toggle value must be 0/1, true/false or on/off."));
        w.checked = on;
        m_widgets[idx].checked = on;
        persist();
        rebuild();
        sendValue = on ? QStringLiteral("1") : QStringLiteral("0");
    } else if (w.type == QStringLiteral("slider") || w.type == QStringLiteral("spin") || w.type == QStringLiteral("dial")) {
        bool ok = false;
        int v = valueText.toInt(&ok);
        if (!ok)
            return failWith(tr("Controller widget '%1' requires a numeric value.").arg(w.name));
        v = qBound(w.minValue, v, w.maxValue);
        w.value = v;
        m_widgets[idx].value = v;
        persist();
        if (w.type == QStringLiteral("slider") || w.type == QStringLiteral("dial"))
            rebuild();
        sendValue = QString::number(v);
    } else if (w.type == QStringLiteral("button")) {
        sendValue = QStringLiteral("1");
    }
    // lineedit: valueText is sent verbatim.
    sendFor(w, sendValue);
    return true;
}

void ControllerPanel::persist() const
{
    if (!m_store)
        return;
    QJsonArray arr;
    for (const ControllerWidget &w : m_widgets)
        arr.append(widgetToJson(w));
    m_store->setControllerWidgets(arr);
}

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
        empty->setStyleSheet(QStringLiteral("color: #848d97;"));
        m_grid->addWidget(empty, 0, 0, 1, 2);
        return;
    }

    for (int i = 0; i < m_widgets.size(); ++i) {
        const ControllerWidget w = m_widgets.at(i);
        auto *box = new QGroupBox(w.name.isEmpty() ? typeLabel(w.type) : w.name, m_canvas);
        auto *layout = new QVBoxLayout(box);

        auto *head = new QHBoxLayout();
        auto *kind = new QLabel(typeLabel(w.type), box);
        kind->setStyleSheet(QStringLiteral("color: #848d97;"));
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
            dot->setStyleSheet(QStringLiteral("color: #555555; font-size: 20px;"));
            layout->addWidget(dot);
            auto *timer = new QTimer(box);
            timer->setSingleShot(true);
            connect(timer, &QTimer::timeout, this, [dot] { dot->setStyleSheet(QStringLiteral("color: #555555; font-size: 20px;")); });
            m_ledDots.insert(id, dot);
            m_ledTimers.insert(id, timer);
        }

        m_grid->addWidget(box, i / 2, i % 2);
    }
}

void ControllerPanel::sendFor(const ControllerWidget &widget, const QString &valueText)
{
    if (!isSendableType(widget.type))
        return;
    if (!m_session || !m_session->isOpen()) {
        emit transmitError(tr("Not connected — controller widget '%1' not sent.").arg(widget.name));
        return;
    }
    const QString rendered = QString(widget.payload).replace(QStringLiteral("%v"), valueText);
    QByteArray bytes;
    if (widget.isHex) {
        const HexParseResult parsed = HexCodec::parse(rendered);
        if (!parsed.ok) {
            emit transmitError(parsed.error);
            return;
        }
        bytes = parsed.bytes;
    } else {
        bytes = HexCodec::fromEscapedAscii(rendered);
    }
    switch (widget.ending) {
    case 1:
        bytes += '\n';
        break;
    case 2:
        bytes += '\r';
        break;
    case 3:
        bytes += "\r\n";
        break;
    default:
        break;
    }
    if (!m_session->send(bytes))
        emit transmitError(tr("Not connected — controller widget '%1' not sent.").arg(widget.name));
}

void ControllerPanel::flashLed(const QString &id)
{
    QLabel *dot = m_ledDots.value(id);
    if (!dot)
        return;
    dot->setStyleSheet(QStringLiteral("color: #2fbf71; font-size: 20px;"));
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

void ControllerPanel::onAddClicked()
{
    ControllerWidget w = defaultWidget(m_typeBox->currentData().toString());
    w.id = newId();
    WidgetEditor editor(w, this);
    if (editor.exec() == QDialog::Accepted)
        addWidget(editor.result());
}

void ControllerPanel::onEditClicked(const QString &id)
{
    for (int i = 0; i < m_widgets.size(); ++i) {
        if (m_widgets.at(i).id != id)
            continue;
        WidgetEditor editor(m_widgets.at(i), this);
        if (editor.exec() == QDialog::Accepted) {
            m_widgets[i] = editor.result();
            persist();
            rebuild();
        }
        return;
    }
}

void ControllerPanel::onDeleteClicked(const QString &id)
{
    for (int i = 0; i < m_widgets.size(); ++i) {
        if (m_widgets.at(i).id == id) {
            m_widgets.removeAt(i);
            break;
        }
    }
    persist();
    rebuild();
}

} // namespace ioview

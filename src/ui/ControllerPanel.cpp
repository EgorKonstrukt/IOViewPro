// SPDX-License-Identifier: MPL-2.0
#include "ui/ControllerPanel.h"
#include "ui/Palette.h"

#include "core/Session.h"
#include "core/SettingsStore.h"
#include "ui/ControllerWidgetEditor.h"
#include "ui/ControllerWidgetJson.h"
#include "utils/HexCodec.h"

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QUuid>
#include <QVBoxLayout>

namespace ioview {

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
    hint->setStyleSheet(QStringLiteral("color: %1;").arg(palette::kMutedText.name()));
    root->addWidget(hint);

    if (m_store) {
        for (const QJsonValue &value : m_store->controllerWidgets()) {
            ControllerWidget w = controllerWidgetFromJson(value.toObject());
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
        arr.append(controllerWidgetToJson(w));
    m_store->setControllerWidgets(arr);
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

void ControllerPanel::onAddClicked()
{
    ControllerWidget w = defaultControllerWidget(m_typeBox->currentData().toString());
    w.id = newId();
    ControllerWidgetEditor editor(w, this);
    if (editor.exec() == QDialog::Accepted)
        addWidget(editor.result());
}

void ControllerPanel::onEditClicked(const QString &id)
{
    for (int i = 0; i < m_widgets.size(); ++i) {
        if (m_widgets.at(i).id != id)
            continue;
        ControllerWidgetEditor editor(m_widgets.at(i), this);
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

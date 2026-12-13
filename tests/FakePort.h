// SPDX-License-Identifier: MPL-2.0
// IOViewPro — deterministic in-process transport for tests.
#pragma once

#include "io/AbstractPort.h"

namespace ioview {

/// Test transport: the test decides when bytes arrive and records TX.
class FakePort : public AbstractPort {
public:
    explicit FakePort(QObject *parent = nullptr)
        : AbstractPort(parent)
    {
    }

    QString displayName() const override { return QStringLiteral("FAKE"); }
    PortType type() const override { return PortType::Serial; }
    bool isOpen() const override { return m_open; }

    bool open() override
    {
        if (m_open)
            return true;
        m_open = true;
        emit opened();
        return true;
    }
    void close() override
    {
        if (!m_open)
            return;
        m_open = false;
        emit closed();
    }
    qint64 write(const QByteArray &data) override
    {
        if (!m_open)
            return -1;
        written += data;
        emit bytesWritten(data.size());
        return data.size();
    }

    void feed(const QByteArray &data) { emit bytesReceived(data, displayName()); }

    QByteArray written;
    bool m_open = false;
};

} // namespace ioview

// SPDX-License-Identifier: MPL-2.0
// IOViewPro — platform-shared serial backend state (ctor, status, fail).
// Platform specifics live in SerialPortBackendWin.cpp / SerialPortBackendPosix.cpp.
#include "io/SerialPortBackend.h"

namespace ioview {

SerialPortBackend::SerialPortBackend(SerialSettings settings, QObject *parent)
    : AbstractPort(parent)
    , m_settings(settings)
{
}

SerialPortBackend::~SerialPortBackend()
{
    close();
}

QString SerialPortBackend::displayName() const
{
    return QStringLiteral("%1 @ %2").arg(m_settings.portName).arg(m_settings.baudRate);
}

bool SerialPortBackend::isOpen() const
{
    return m_open.load();
}

QString SerialPortBackend::extraStatus() const
{
    if (!isOpen()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_lastError;
    }
    const char *par = "N";
    if (m_settings.parity == 1)
        par = "O";
    else if (m_settings.parity == 2)
        par = "E";
    return QStringLiteral("%1-%2-%3").arg(m_settings.dataBits).arg(QLatin1String(par)).arg(m_settings.stopBits);
}

void SerialPortBackend::fail(const QString &message)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_lastError = message;
    }
    emit errorOccurred(message);
}

} // namespace ioview


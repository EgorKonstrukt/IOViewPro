// SPDX-License-Identifier: MPL-2.0
#include "io/PortFactory.h"

#include "io/SerialPortBackend.h"
#include "io/TcpClientBackend.h"
#include "io/TcpServerBackend.h"
#include "io/UdpBackend.h"

namespace ioview {

AbstractPort *PortFactory::createSerial(const SerialSettings &s, QObject *parent)
{
    return new SerialPortBackend(s, parent);
}

AbstractPort *PortFactory::createTcpClient(const TcpClientSettings &s, QObject *parent)
{
    return new TcpClientBackend(s, parent);
}

AbstractPort *PortFactory::createTcpServer(const TcpServerSettings &s, QObject *parent)
{
    return new TcpServerBackend(s, parent);
}

AbstractPort *PortFactory::createUdp(const UdpSettings &s, QObject *parent)
{
    return new UdpBackend(s, parent);
}

} // namespace ioview

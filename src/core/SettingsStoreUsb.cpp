// SPDX-License-Identifier: MPL-2.0
// IOViewPro — SettingsStore raw-USB settings persistence.
#include "core/SettingsStore.h"

namespace ioview {

UsbSettings SettingsStore::usb() const
{
    const UsbSettings d;
    return UsbSettings::fromMap(
        {{QStringLiteral("vid"), m_settings.value(QStringLiteral("v2/usb/vid"), d.vid)},
         {QStringLiteral("pid"), m_settings.value(QStringLiteral("v2/usb/pid"), d.pid)},
         {QStringLiteral("serial"), m_settings.value(QStringLiteral("v2/usb/serial"), d.serial)},
         {QStringLiteral("interfaceNumber"), m_settings.value(QStringLiteral("v2/usb/interfaceNumber"), d.interfaceNumber)},
         {QStringLiteral("transferType"), m_settings.value(QStringLiteral("v2/usb/transferType"), d.transferType)},
         {QStringLiteral("inEndpoint"), m_settings.value(QStringLiteral("v2/usb/inEndpoint"), (int)d.inEndpoint)},
         {QStringLiteral("outEndpoint"), m_settings.value(QStringLiteral("v2/usb/outEndpoint"), (int)d.outEndpoint)}});
}
void SettingsStore::setUsb(const UsbSettings &s)
{
    m_settings.setValue(QStringLiteral("v2/usb/vid"), s.vid);
    m_settings.setValue(QStringLiteral("v2/usb/pid"), s.pid);
    m_settings.setValue(QStringLiteral("v2/usb/serial"), s.serial);
    m_settings.setValue(QStringLiteral("v2/usb/interfaceNumber"), s.interfaceNumber);
    m_settings.setValue(QStringLiteral("v2/usb/transferType"), s.transferType);
    m_settings.setValue(QStringLiteral("v2/usb/inEndpoint"), (int)s.inEndpoint);
    m_settings.setValue(QStringLiteral("v2/usb/outEndpoint"), (int)s.outEndpoint);
}

} // namespace ioview


#pragma once

#include <QString>
#include <QVector>

struct UsbInterface
{
    quint8 cls;
    quint8 subcls;
    quint8 protocol;
};

// What is known about a USB device of this computer without opening it
struct UsbDevice
{
    quint8 bus = 0;
    quint8 address = 0;

    // Ports from the root hub down to the device
    QVector<quint8> ports;

    quint16 vendor = 0;
    quint16 product = 0;
    quint16 version = 0;
    quint8 cls = 0;
    quint8 subcls = 0;
    quint8 protocol = 0;
    QVector<UsbInterface> interfaces;

    // What the device or the list of known devices says, may be empty
    QString name;

    // Changes when the device is plugged in again
    QString id() const
    {
        return QStringLiteral("%1-%2").arg(bus).arg(address);
    }

    QString ids() const
    {
        return QStringLiteral("%1:%2")
                .arg(vendor, 4, 16, QLatin1Char('0'))
                .arg(product, 4, 16, QLatin1Char('0'));
    }

    QString label() const
    {
        return name.isEmpty() ? QStringLiteral("USB device %1").arg(ids()) : name;
    }

    // For the log
    QString described() const
    {
        return name.isEmpty() ? label() : QStringLiteral("%1 (%2)").arg(name, ids());
    }

    bool mayBeStorage() const
    {
        // Composite devices may expose storage on just one interface.
        if (cls == 0x08 || interfaces.isEmpty()) {
            return true;
        }
        for (const UsbInterface& iface : interfaces) {
            if (iface.cls == 0x08) {
                return true;
            }
        }
        return false;
    }

    bool isHub() const
    {
        if (cls == 0x09) {
            return true;
        }
        for (const UsbInterface& iface : interfaces) {
            if (iface.cls == 0x09) {
                return true;
            }
        }
        return false;
    }
};

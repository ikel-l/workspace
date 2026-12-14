#pragma once

#include "usbdevice.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVector>

#include <usbredirfilter.h>

// What the GorizontVS client that started this program allows to do with the USB devices
// of this computer, and where the virtual machine waits for them.
//
// Comes with the environment, GORIZONTVS_USB, as JSON:
//
//   {"ports": [41001, 41002],
//    "rules": [{"class": 3, "allow": false}, {"class": 8, "allow": true}],
//    "default": false, "existing": false, "new": true}
//
// ports     TCP ports on 127.0.0.1, one for a device redirected at the same time: the local
//           ends of the tunnels to the USB redirection slots of the virtual machine
// rules     checked in this order, the first one that applies decides; "class" is a USB class,
//           "vendor", "product" and "version" may narrow a rule down
// default   what to do with a device no rule applies to
// existing  redirect the allowed devices that are plugged in when the stream starts
// new       redirect an allowed device plugged in while the stream window has the focus
//
// A hub is never redirected, whatever the rules are.
class UsbSettings
{
public:
    // Read once and removed: programs started by this one have no business with it
    static UsbSettings fromEnvironment();

    // Empty settings and the reason in error when the text is not what is described above
    static UsbSettings parse(const QByteArray& json, QString* error = nullptr);

    bool isEnabled() const
    {
        return !ports.isEmpty();
    }

    bool allows(const UsbDevice& device) const;

    QList<quint16> ports;
    QVector<usbredirfilter_rule> rules;
    bool defaultAllow = false;
    bool existing = false;
    bool fresh = false;
};

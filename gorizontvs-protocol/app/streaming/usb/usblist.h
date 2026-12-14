#pragma once

#include "usbdevice.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

struct libusb_context;
struct libusb_device;

// The names of the vendors and of the devices the system knows, usb.ids
class UsbIds
{
public:
    explicit UsbIds(const QStringList& paths = QStringList());

    // "Vendor Device", "Vendor" or nothing
    QString name(quint16 vendor, quint16 product);

private:
    void load();

    QStringList m_Paths;
    bool m_Loaded;
    QHash<quint16, QString> m_Vendors;
    QHash<quint32, QString> m_Products;
};

// What the system tells about a USB device apart from its descriptors: how it is called and
// whether a file system that lives on it is mounted.
class UsbSystemInfo
{
public:
    // What differs from one system to another:
    //   Linux   the system tells the names, gives away a device it has a driver for, and
    //           gets it back afterwards
    //   Mac     the names are asked from the devices; a device the system has a driver for
    //           stays with the system, and a device nobody has set up is listed too
    //   Windows the system tells the names. With UsbDk a device is taken from the system
    //           by opening it, so it is never opened to be asked about anything; without
    //           UsbDk only the devices that have the WinUSB driver can be had. A drive goes
    //           only when it is asked for, and is unmounted first
    enum Kind {
        Linux,
        Mac,
        Windows
    };

    explicit UsbSystemInfo(const QString& sysfs = QString(), const QString& mounts = QString(),
                           const QStringList& usbIds = QStringList());

    Kind kind() const
    {
        return m_Kind;
    }

    // For the tests: the ways of another system
    void setKind(Kind kind)
    {
        m_Kind = kind;
    }

    // Whether opening a device takes it away from the system and from the driver the
    // system has for it: Windows with UsbDk
    bool captures() const
    {
        return m_Captures;
    }

    void setCaptures(bool captures)
    {
        m_Captures = captures;
    }

    // Whether the device can be had while captures() is false: Windows has no driver of
    // its own for it. Asked from the system, the device is not touched
    bool opensWithoutCapture(const UsbDevice& device) const;

    // Why a device the system has a driver for cannot be had while captures() is false:
    //   usbdk    UsbDk is not installed
    //   windows  there is no UsbDk for this computer, which is Windows on ARM
    QString captureMissing() const
    {
        return m_CaptureMissing;
    }

    void setCaptureMissing(const QString& reason)
    {
        m_CaptureMissing = reason;
    }

    QString name(const UsbDevice& device);

    // Where the file systems of the device are mounted. Taking such a device away from the
    // system is what pulling it out without unmounting is: the data being written is lost
    QStringList mountPoints(const UsbDevice& device) const;

private:
    // The directory of the device, <bus>-<port>.<port>..., or nothing
    QString node(const UsbDevice& device) const;

    Kind m_Kind;
    bool m_Captures;
    QString m_CaptureMissing;
    QString m_Sysfs;
    QString m_Mounts;
    UsbIds m_Ids;
};

// Lists the devices plugged into this computer. Hubs are left out: they are never redirected.
class UsbLister
{
public:
    UsbLister(libusb_context* context, UsbSystemInfo* info);

    // False when the list could not be taken; devices is left alone then
    bool list(QList<UsbDevice>& devices);

    // The device as libusb knows it, to be released with libusb_unref_device(), or nullptr
    // when it is gone
    libusb_device* find(const UsbDevice& device);

    // False for a device that has no configuration set, unless such devices are wanted:
    // the interfaces are the ones of its first configuration then
    static bool describe(libusb_device* handle, UsbDevice& device, bool unconfigured = false);

    // The text of a string descriptor as the device sends it, nothing when it is not one
    static QString stringOf(const QByteArray& descriptor);

    // Whether the system has a driver at work with the device. Nothing is asked from the
    // device itself, and nothing is taken from anybody
    static bool hasDriver(libusb_device* handle);

private:
    QString ask(libusb_device* handle);

    libusb_context* m_Context;
    UsbSystemInfo* m_Info;
    QHash<QString, QString> m_Names;

    // What was listed the last time
    QHash<QString, UsbDevice> m_Known;

    // How many times in a row a device was found, and whether anything was listed yet
    QHash<QString, int> m_Seen;
    bool m_Listed;
};

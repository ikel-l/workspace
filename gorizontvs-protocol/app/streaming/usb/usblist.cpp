#include "usblist.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <libusb.h>

#ifdef Q_OS_WIN
#include "usbwindows.h"
// What the headers of Windows make of a word libusb uses
#ifdef interface
#undef interface
#endif
#endif

#define USB_MAX_NAME 80
#define USB_MAX_PORTS 7

// How deep the disks of a device are looked for below the device
#define USB_MAX_DEPTH 8

// How long a device is waited for when it is asked for its name
#define USB_ASK_WAIT_MS 300

// How many times in a row a device is found before it is listed where the system does not
// give away what it has a driver for: the time the system needs to set up a device that
// was just plugged in. Taken earlier, the device would be left without its driver
#define USB_SETTLE_LISTS 5

static QString readLine(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    return QString::fromUtf8(file.read(256)).trimmed();
}

static QString clean(const QString& text)
{
    QString result;
    for (QChar ch : text) {
        result.append(ch.isPrint() ? ch : QLatin1Char(' '));
    }
    return result.simplified().left(USB_MAX_NAME);
}

UsbIds::UsbIds(const QStringList& paths)
    : m_Paths(paths),
      m_Loaded(false)
{
    if (m_Paths.isEmpty()) {
        m_Paths << QStringLiteral("/usr/share/hwdata/usb.ids")
                << QStringLiteral("/usr/share/misc/usb.ids")
                << QStringLiteral("/var/lib/usbutils/usb.ids")
                << QStringLiteral("/usr/share/usb.ids");
    }
}

void UsbIds::load()
{
    m_Loaded = true;

    for (const QString& path : m_Paths) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }

        // Vendors start a line, "046d  Logitech, Inc."; their devices follow, each after a tab.
        // Then come the lists of classes and the like, which start with a letter and a space
        bool known = false;
        quint16 vendor = 0;
        while (!file.atEnd()) {
            QByteArray line = file.readLine(1024);
            while (line.endsWith('\n') || line.endsWith('\r')) {
                line.chop(1);
            }
            if (line.isEmpty() || line.startsWith('#')) {
                continue;
            }

            int tabs = 0;
            while (tabs < line.size() && line[tabs] == '\t') {
                tabs++;
            }
            if (tabs > 1) {
                continue;
            }

            bool ok = false;
            quint16 code = line.mid(tabs, 4).toUShort(&ok, 16);
            if (!ok || line.size() < tabs + 6 || line[tabs + 4] != ' ') {
                known = false;
                continue;
            }
            QString name = clean(QString::fromUtf8(line.mid(tabs + 5)));

            if (tabs == 0) {
                known = true;
                vendor = code;
                m_Vendors.insert(vendor, name);
            }
            else if (known) {
                m_Products.insert((static_cast<quint32>(vendor) << 16) | code, name);
            }
        }

        if (!m_Vendors.isEmpty()) {
            return;
        }
    }
}

QString UsbIds::name(quint16 vendor, quint16 product)
{
    if (!m_Loaded) {
        load();
    }

    QString vendorName = m_Vendors.value(vendor);
    QString productName = m_Products.value((static_cast<quint32>(vendor) << 16) | product);
    return clean(vendorName + QLatin1Char(' ') + productName);
}

UsbSystemInfo::UsbSystemInfo(const QString& sysfs, const QString& mounts, const QStringList& usbIds)
#if defined(Q_OS_DARWIN)
    : m_Kind(Mac),
#elif defined(Q_OS_WIN)
    : m_Kind(Windows),
#else
    : m_Kind(Linux),
#endif
      m_Captures(false),
      m_CaptureMissing(QStringLiteral("usbdk")),
      m_Sysfs(sysfs.isEmpty() ? QStringLiteral("/sys/bus/usb/devices") : sysfs),
      m_Mounts(mounts.isEmpty() ? QStringLiteral("/proc/self/mounts") : mounts),
      m_Ids(usbIds)
{
}

QString UsbSystemInfo::node(const UsbDevice& device) const
{
    if (device.ports.isEmpty()) {
        return QString();
    }

    QString entry = QString::number(device.bus) + QLatin1Char('-');
    for (int i = 0; i < device.ports.size(); i++) {
        if (i > 0) {
            entry.append(QLatin1Char('.'));
        }
        entry.append(QString::number(device.ports[i]));
    }

    // The same place may be taken by another device by now
    QString path = m_Sysfs + QLatin1Char('/') + entry;
    if (readLine(path + QStringLiteral("/devnum")).toInt() != device.address) {
        return QString();
    }
    return path;
}

QString UsbSystemInfo::name(const UsbDevice& device)
{
#ifdef Q_OS_WIN
    if (m_Kind == Windows) {
        QString said = clean(UsbWindows::name(device.vendor, device.product,
                                              device.ports.isEmpty() ? 0 : device.ports.last()));
        if (!said.isEmpty()) {
            return said;
        }
    }
#endif
    QString path = node(device);
    if (!path.isEmpty()) {
        QString said = clean(readLine(path + QStringLiteral("/manufacturer")) + QLatin1Char(' ') +
                             readLine(path + QStringLiteral("/product")));
        if (!said.isEmpty()) {
            return said;
        }
    }
    return m_Ids.name(device.vendor, device.product);
}

bool UsbSystemInfo::opensWithoutCapture(const UsbDevice& device) const
{
#ifdef Q_OS_WIN
    return UsbWindows::hasGenericDriver(device.vendor, device.product,
                                        device.ports.isEmpty() ? 0 : device.ports.last());
#else
    Q_UNUSED(device);
    return false;
#endif
}

static void findDisks(const QString& folder, int depth, QSet<QString>& disks)
{
    if (depth > USB_MAX_DEPTH) {
        return;
    }

    const QFileInfoList children = QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QFileInfo& child : children) {
        if (child.fileName() != QLatin1String("block")) {
            findDisks(child.filePath(), depth + 1, disks);
            continue;
        }

        // block/sdb, and the partitions inside: block/sdb/sdb1
        const QStringList names = QDir(child.filePath()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& disk : names) {
            disks.insert(disk);
            const QStringList parts = QDir(child.filePath() + QLatin1Char('/') + disk)
                    .entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString& part : parts) {
                if (part.startsWith(disk)) {
                    disks.insert(part);
                }
            }
        }
    }
}

QStringList UsbSystemInfo::mountPoints(const UsbDevice& device) const
{
    QStringList points;

    QString path = node(device);
    if (path.isEmpty()) {
        return points;
    }

    QSet<QString> disks;
    findDisks(QFileInfo(path).canonicalFilePath(), 0, disks);
    if (disks.isEmpty()) {
        return points;
    }

    QFile file(m_Mounts);
    if (!file.open(QIODevice::ReadOnly)) {
        return points;
    }
    // Not atEnd(): the files of /proc have no size
    for (;;) {
        QByteArray line = file.readLine(4096);
        if (line.isEmpty()) {
            break;
        }
        QList<QByteArray> fields = line.simplified().split(' ');
        if (fields.size() < 2 || !fields[0].startsWith("/dev/")) {
            continue;
        }
        if (disks.contains(QString::fromUtf8(fields[0].mid(fields[0].lastIndexOf('/') + 1)))) {
            points.append(QString::fromUtf8(fields[1].replace("\\040", " ")));
        }
    }
    return points;
}

UsbLister::UsbLister(libusb_context* context, UsbSystemInfo* info)
    : m_Context(context),
      m_Info(info),
      m_Listed(false)
{
}

QString UsbLister::stringOf(const QByteArray& descriptor)
{
    // The length, the kind, then UTF-16 with the low byte first
    if (descriptor.size() < 2 || static_cast<quint8>(descriptor[1]) != LIBUSB_DT_STRING) {
        return QString();
    }

    int size = qMin(static_cast<int>(static_cast<quint8>(descriptor[0])), static_cast<int>(descriptor.size()));
    QString text;
    for (int i = 2; i + 1 < size; i += 2) {
        text.append(QChar(static_cast<ushort>(static_cast<quint8>(descriptor[i]) |
                                              (static_cast<quint8>(descriptor[i + 1]) << 8))));
    }
    return text;
}

// What the device calls itself. It is opened for that and closed at once; the system lets
// a device it works with be asked too, and the device is not taken from anybody
QString UsbLister::ask(libusb_device* handle)
{
    libusb_device_descriptor descriptor;
    if (libusb_get_device_descriptor(handle, &descriptor) != 0 ||
            (descriptor.iManufacturer == 0 && descriptor.iProduct == 0)) {
        return QString();
    }

    libusb_device_handle* opened = nullptr;
    if (libusb_open(handle, &opened) != 0 || opened == nullptr) {
        return QString();
    }

    auto fetch = [opened](quint8 index, quint16 language) {
        unsigned char data[255];
        int size = libusb_control_transfer(opened, LIBUSB_ENDPOINT_IN, LIBUSB_REQUEST_GET_DESCRIPTOR,
                                           static_cast<uint16_t>((LIBUSB_DT_STRING << 8) | index), language,
                                           data, sizeof(data), USB_ASK_WAIT_MS);
        return size > 0 ? QByteArray(reinterpret_cast<const char*>(data), size) : QByteArray();
    };

    // The languages the device speaks; the first one is the one it prefers
    QString name;
    QByteArray languages = fetch(0, 0);
    if (languages.size() >= 4 && static_cast<quint8>(languages[1]) == LIBUSB_DT_STRING) {
        quint16 language = static_cast<quint16>(static_cast<quint8>(languages[2]) |
                                                (static_cast<quint8>(languages[3]) << 8));
        if (descriptor.iManufacturer != 0) {
            name = stringOf(fetch(descriptor.iManufacturer, language));
        }
        if (descriptor.iProduct != 0) {
            name += QLatin1Char(' ') + stringOf(fetch(descriptor.iProduct, language));
        }
    }

    libusb_close(opened);
    return clean(name);
}

bool UsbLister::hasDriver(libusb_device* handle)
{
    // A device without a configuration has no interfaces, and nobody works with it
    libusb_config_descriptor* config = nullptr;
    if (libusb_get_active_config_descriptor(handle, &config) != 0 || config == nullptr) {
        return false;
    }

    // "Cannot tell" is "no": whether the device may be taken is seen when it is
    bool found = false;
    libusb_device_handle* opened = nullptr;
    if (libusb_open(handle, &opened) == 0 && opened != nullptr) {
        for (int i = 0; i < config->bNumInterfaces && !found; i++) {
            if (config->interface[i].num_altsetting > 0) {
                found = libusb_kernel_driver_active(opened, config->interface[i].altsetting[0].bInterfaceNumber) == 1;
            }
        }
        libusb_close(opened);
    }

    libusb_free_config_descriptor(config);
    return found;
}

bool UsbLister::describe(libusb_device* handle, UsbDevice& device, bool unconfigured)
{
    libusb_device_descriptor descriptor;
    if (libusb_get_device_descriptor(handle, &descriptor) != 0) {
        return false;
    }

    // What tells one device from another is filled in even when the rest cannot be
    device.bus = libusb_get_bus_number(handle);
    device.address = libusb_get_device_address(handle);
    device.vendor = descriptor.idVendor;
    device.product = descriptor.idProduct;
    device.version = descriptor.bcdDevice;
    device.cls = descriptor.bDeviceClass;
    device.subcls = descriptor.bDeviceSubClass;
    device.protocol = descriptor.bDeviceProtocol;

    uint8_t ports[USB_MAX_PORTS];
    int count = libusb_get_port_numbers(handle, ports, USB_MAX_PORTS);
    for (int i = 0; i < count; i++) {
        device.ports.append(ports[i]);
    }

    // A device that is being set up has no configuration yet; it is seen again in a moment
    libusb_config_descriptor* config = nullptr;
    int err = libusb_get_active_config_descriptor(handle, &config);
    if (err == LIBUSB_ERROR_NOT_FOUND && unconfigured) {
        // Unless the system leaves the devices it has no driver for that way for good
        config = nullptr;
        err = libusb_get_config_descriptor(handle, 0, &config);
    }
    if (err != 0 || config == nullptr) {
        return false;
    }
    for (int i = 0; i < config->bNumInterfaces; i++) {
        if (config->interface[i].num_altsetting < 1) {
            continue;
        }
        const libusb_interface_descriptor& iface = config->interface[i].altsetting[0];
        device.interfaces.append(UsbInterface{iface.bInterfaceClass,
                                              iface.bInterfaceSubClass,
                                              iface.bInterfaceProtocol});
    }
    libusb_free_config_descriptor(config);

    return true;
}

bool UsbLister::list(QList<UsbDevice>& devices)
{
    libusb_device** handles = nullptr;
    ssize_t count = libusb_get_device_list(m_Context, &handles);
    if (count < 0) {
        return false;
    }

    bool mac = m_Info->kind() == UsbSystemInfo::Mac;
    // Windows sets a new device up too, and a device taken in the middle of that is left
    // half set up when it comes back
    int settle = mac || m_Info->kind() == UsbSystemInfo::Windows ? USB_SETTLE_LISTS : 1;

    QList<UsbDevice> found;
    QHash<QString, QString> names;
    QHash<QString, int> seen;
    QHash<QString, UsbDevice> known;
    for (ssize_t i = 0; i < count; i++) {
        UsbDevice device;
        bool described = describe(handles[i], device, mac);
        QString key = device.id() + QLatin1Char('/') + device.ids();
        if (!described && mac && m_Known.contains(key)) {
            // There a reset plugs the device in anew, and until that is over the device
            // cannot be asked about its interfaces. It has not gone anywhere
            device = m_Known.value(key);
            described = true;
        }
        if (!described || device.isHub()) {
            continue;
        }

        // What was there before the first look has been set up long ago
        int times = m_Listed ? qMin(m_Seen.value(key) + 1, settle) : settle;
        seen.insert(key, times);
        if (times < settle) {
            continue;
        }

        // Asked once: a device does not change its name
        if (!m_Names.contains(key)) {
            QString name = mac ? ask(handles[i]) : QString();
            m_Names.insert(key, name.isEmpty() ? m_Info->name(device) : name);
        }
        device.name = m_Names.value(key);
        names.insert(key, device.name);
        known.insert(key, device);

        found.append(device);
    }
    libusb_free_device_list(handles, 1);

    m_Names = names;
    m_Known = known;
    m_Seen = seen;
    m_Listed = true;
    devices = found;
    return true;
}

libusb_device* UsbLister::find(const UsbDevice& device)
{
    libusb_device** handles = nullptr;
    ssize_t count = libusb_get_device_list(m_Context, &handles);
    if (count < 0) {
        return nullptr;
    }

    libusb_device* result = nullptr;
    for (ssize_t i = 0; i < count && result == nullptr; i++) {
        libusb_device_descriptor descriptor;
        if (libusb_get_bus_number(handles[i]) == device.bus &&
                libusb_get_device_address(handles[i]) == device.address &&
                libusb_get_device_descriptor(handles[i], &descriptor) == 0 &&
                descriptor.idVendor == device.vendor && descriptor.idProduct == device.product) {
            result = libusb_ref_device(handles[i]);
        }
    }
    libusb_free_device_list(handles, 1);
    return result;
}

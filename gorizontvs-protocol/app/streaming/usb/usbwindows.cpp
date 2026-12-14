#include "usbwindows.h"

#include <QStringList>
#include <QThread>
#include <QVector>
#include <QtDebug>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cfgmgr32.h>
#include <devpropdef.h>
#include <winioctl.h>

// How deep the disks of a device are looked for below the device
#define USB_MAX_DEPTH 8

// How long a volume is waited for: what was just closed is let go in a moment
#define USB_LOCK_ATTEMPTS 10
#define USB_LOCK_DELAY_MS 100

namespace {

// What the device said it is when it was plugged in, DEVPKEY_Device_BusReportedDeviceDesc
const DEVPROPKEY kSaidName = {{0x540b947e, 0x8b40, 0x45bc, {0xa8, 0xa2, 0x6a, 0x0b, 0x89, 0x4c, 0xbd, 0xa2}}, 4};

// The disks: what they are for the system, and how programs get to them, GUID_DEVINTERFACE_DISK
const wchar_t kDiskClass[] = L"{4d36e967-e325-11ce-bfc1-08002be10318}";
GUID kDiskInterface = {0x53f56307, 0xb6bf, 0x11d0, {0x94, 0xf2, 0x00, 0xa0, 0xc9, 0x1e, 0xfb, 0x8b}};

const wchar_t* wide(const QString& text)
{
    return reinterpret_cast<const wchar_t*>(text.utf16());
}

QString textProperty(DEVINST node, ULONG property)
{
    wchar_t text[512] = {};
    ULONG size = sizeof(text) - sizeof(wchar_t);
    ULONG type = 0;
    if (CM_Get_DevNode_Registry_PropertyW(node, property, &type, text, &size, 0) != CR_SUCCESS || type != REG_SZ) {
        return QString();
    }
    return QString::fromWCharArray(text).simplified();
}

// The devices of that kind that are plugged in: USB\VID_0781&PID_5595\<serial number>.
// The interfaces of a device that has several are USB\VID_...&PID_...&MI_00\...: not those
QVector<DEVINST> nodesOf(quint16 vendor, quint16 product, int port)
{
    QVector<DEVINST> nodes;

    const ULONG flags = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
    ULONG size = 0;
    if (CM_Get_Device_ID_List_SizeW(&size, L"USB", flags) != CR_SUCCESS || size < 2) {
        return nodes;
    }
    QVector<wchar_t> ids(static_cast<int>(size) + 1, 0);
    if (CM_Get_Device_ID_ListW(L"USB", ids.data(), size, flags) != CR_SUCCESS) {
        return nodes;
    }

    const QString wanted = QStringLiteral("USB\\VID_%1&PID_%2\\")
            .arg(vendor, 4, 16, QLatin1Char('0'))
            .arg(product, 4, 16, QLatin1Char('0'));
    for (const wchar_t* id = ids.constData(); *id != 0; id += wcslen(id) + 1) {
        if (!QString::fromWCharArray(id).startsWith(wanted, Qt::CaseInsensitive)) {
            continue;
        }

        DEVINST node = 0;
        if (CM_Locate_DevNodeW(&node, const_cast<wchar_t*>(id), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) {
            continue;
        }

        // The address of a USB device is the port of the hub it is plugged into
        if (port > 0) {
            DWORD address = 0;
            ULONG length = sizeof(address);
            if (CM_Get_DevNode_Registry_PropertyW(node, CM_DRP_ADDRESS, nullptr, &address, &length, 0) == CR_SUCCESS &&
                    address != static_cast<DWORD>(port)) {
                continue;
            }
        }
        nodes.append(node);
    }
    return nodes;
}

// The number the system gave to the disk, or to the disk a volume lives on. Nothing is
// asked from the disk itself, and no rights are needed
bool diskOf(const QString& path, DWORD* number)
{
    HANDLE handle = CreateFileW(wide(path), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    STORAGE_DEVICE_NUMBER found = {};
    DWORD got = 0;
    bool ok = DeviceIoControl(handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &found, sizeof(found), &got, nullptr) &&
            found.DeviceType == FILE_DEVICE_DISK;
    CloseHandle(handle);

    if (ok) {
        *number = found.DeviceNumber;
    }
    return ok;
}

void findDisks(DEVINST node, int depth, QVector<DWORD>& disks)
{
    DEVINST child = 0;
    if (depth > USB_MAX_DEPTH || CM_Get_Child(&child, node, 0) != CR_SUCCESS) {
        return;
    }

    for (;;) {
        wchar_t id[MAX_DEVICE_ID_LEN + 1] = {};
        if (textProperty(child, CM_DRP_CLASSGUID).compare(QString::fromWCharArray(kDiskClass), Qt::CaseInsensitive) == 0 &&
                CM_Get_Device_IDW(child, id, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS) {
            ULONG size = 0;
            if (CM_Get_Device_Interface_List_SizeW(&size, &kDiskInterface, id, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) == CR_SUCCESS &&
                    size > 1) {
                QVector<wchar_t> paths(static_cast<int>(size) + 1, 0);
                if (CM_Get_Device_Interface_ListW(&kDiskInterface, id, paths.data(), size,
                                                  CM_GET_DEVICE_INTERFACE_LIST_PRESENT) == CR_SUCCESS) {
                    for (const wchar_t* path = paths.constData(); *path != 0; path += wcslen(path) + 1) {
                        DWORD number = 0;
                        if (diskOf(QString::fromWCharArray(path), &number) && !disks.contains(number)) {
                            disks.append(number);
                        }
                    }
                }
            }
        }
        findDisks(child, depth + 1, disks);

        DEVINST next = 0;
        if (CM_Get_Sibling(&next, child, 0) != CR_SUCCESS) {
            break;
        }
        child = next;
    }
}

}

QString UsbWindows::name(quint16 vendor, quint16 product, int port)
{
    QVector<DEVINST> nodes = nodesOf(vendor, product, port);
    if (nodes.isEmpty()) {
        // Devices of one kind are called the same
        nodes = nodesOf(vendor, product, 0);
    }

    for (DEVINST node : nodes) {
        wchar_t text[512] = {};
        ULONG size = sizeof(text) - sizeof(wchar_t);
        DEVPROPTYPE type = 0;
        if (CM_Get_DevNode_PropertyW(node, &kSaidName, &type, reinterpret_cast<PBYTE>(text), &size, 0) == CR_SUCCESS &&
                type == DEVPROP_TYPE_STRING) {
            QString said = QString::fromWCharArray(text).simplified();
            if (!said.isEmpty()) {
                return said;
            }
        }

        QString called = textProperty(node, CM_DRP_FRIENDLYNAME);
        if (called.isEmpty()) {
            called = textProperty(node, CM_DRP_DEVICEDESC);
        }
        if (!called.isEmpty()) {
            return called;
        }
    }
    return QString();
}

bool UsbWindows::hasGenericDriver(quint16 vendor, quint16 product, int port)
{
    const QVector<DEVINST> nodes = nodesOf(vendor, product, port);
    for (DEVINST node : nodes) {
        const QString service = textProperty(node, CM_DRP_SERVICE);
        for (const char* generic : {"WinUSB", "libusbK", "libusb0"}) {
            if (service.compare(QLatin1String(generic), Qt::CaseInsensitive) == 0) {
                return true;
            }
        }
    }
    return false;
}

bool UsbWindows::usbDkExists()
{
#if defined(_M_ARM64) || defined(__aarch64__)
    return false;
#else
    // A program for another processor runs on Windows on ARM too. Asked by name: older
    // versions of Windows do not have the function, and are not for ARM either
    typedef BOOL (WINAPI* Asked)(HANDLE, USHORT*, USHORT*);
    Asked ask = reinterpret_cast<Asked>(reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2")));
    USHORT program = 0;
    USHORT computer = 0;
    if (ask != nullptr && ask(GetCurrentProcess(), &program, &computer)) {
        // IMAGE_FILE_MACHINE_ARM64
        return computer != 0xAA64;
    }
    return true;
#endif
}

UsbWindows::Volumes::~Volumes()
{
    release();
}

const char* UsbWindows::Volumes::take(quint16 vendor, quint16 product, int port, const std::atomic<bool>& stop)
{
    release();

    QVector<DEVINST> nodes = nodesOf(vendor, product, port);
    if (nodes.isEmpty()) {
        nodes = nodesOf(vendor, product, 0);
    }
    if (nodes.isEmpty()) {
        // Not known to the system: nothing of it is mounted either
        return nullptr;
    }
    if (nodes.size() > 1) {
        qWarning() << "USB: there are" << nodes.size() << "such drives and they cannot be told apart, unplug the others";
        return "disk_unknown";
    }

    QVector<DWORD> disks;
    findDisks(nodes.first(), 0, disks);
    if (disks.isEmpty()) {
        return nullptr;
    }

    // \\?\Volume{...}\ is the root folder of a volume; without the last backslash it is
    // the volume itself
    QStringList volumes;
    wchar_t volume[MAX_PATH + 1] = {};
    HANDLE search = FindFirstVolumeW(volume, MAX_PATH);
    if (search == INVALID_HANDLE_VALUE) {
        return nullptr;
    }
    do {
        QString found = QString::fromWCharArray(volume);
        while (found.endsWith(QLatin1Char('\\'))) {
            found.chop(1);
        }
        volumes.append(found);
    } while (FindNextVolumeW(search, volume, MAX_PATH));
    FindVolumeClose(search);

    for (const QString& path : volumes) {
        DWORD number = 0;
        if (!diskOf(path, &number) || !disks.contains(number)) {
            continue;
        }

        HANDLE handle = CreateFileW(wide(path), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) {
            handle = CreateFileW(wide(path), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 nullptr, OPEN_EXISTING, 0, nullptr);
        }
        if (handle == INVALID_HANDLE_VALUE) {
            // A user who is not an administrator and a disk that is not a removable one.
            // The drive goes the way it would if it were pulled out
            qWarning() << "USB: a volume of the drive cannot be opened, error" << GetLastError()
                       << "- the drive is taken without unmounting it";
            continue;
        }
        m_Handles.append(handle);

        // What the system has not written yet
        FlushFileBuffers(handle);

        bool locked = false;
        bool empty = false;
        DWORD got = 0;
        DWORD error = 0;
        for (int i = 0; i < USB_LOCK_ATTEMPTS && !locked && !empty && !stop; i++) {
            locked = DeviceIoControl(handle, FSCTL_LOCK_VOLUME, nullptr, 0, nullptr, 0, &got, nullptr);
            if (!locked) {
                // A reader without a card in it has nothing to lose
                error = GetLastError();
                empty = error == ERROR_NOT_READY || error == ERROR_NO_MEDIA_IN_DRIVE;
                if (!empty) {
                    QThread::msleep(USB_LOCK_DELAY_MS);
                }
            }
        }
        if (empty) {
            continue;
        }
        if (!locked && stop) {
            // Not wanted any more: the one who asked says so
            release();
            return nullptr;
        }
        if (!locked) {
            qInfo() << "USB: a volume of the drive is in use, error" << error << "- close its files and folders";
            release();
            return "disk_unmount_failed";
        }

        if (!DeviceIoControl(handle, FSCTL_DISMOUNT_VOLUME, nullptr, 0, nullptr, 0, &got, nullptr)) {
            qWarning() << "USB: a volume of the drive is not unmounted, error" << GetLastError();
            release();
            return "disk_unmount_failed";
        }
    }
    return nullptr;
}

void UsbWindows::Volumes::release()
{
    for (void* handle : m_Handles) {
        // Fails when the drive is gone, which is what was wanted. Otherwise the system
        // mounts the volume again when somebody asks for it
        DWORD got = 0;
        DeviceIoControl(handle, FSCTL_UNLOCK_VOLUME, nullptr, 0, nullptr, 0, &got, nullptr);
        CloseHandle(handle);
    }
    m_Handles.clear();
}

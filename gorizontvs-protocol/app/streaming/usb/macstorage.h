#pragma once

// Included only by the macOS USB redirector. Requires libusb 1.0.30 or later.
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <sys/mount.h>
#include <DiskArbitration/DiskArbitration.h>
#include <QElapsedTimer>
#include <atomic>
#include <libusb.h>
#if LIBUSB_API_VERSION < 0x0100010C
#error "macOS storage redirection requires libusb 1.0.30 or later"
#endif
#include <QByteArray>
#include <QVector>
#include <QDebug>

namespace MacStorage {

inline bool propertyEquals(io_registry_entry_t entry, CFStringRef key, CFTypeRef expected)
{
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    if (!value)
        return false;
    bool equal = CFEqual(value, expected);
    CFRelease(value);
    return equal;
}

inline QByteArray bsdName(io_registry_entry_t entry)
{
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, CFSTR("BSD Name"), kCFAllocatorDefault, 0);
    char name[64] = {};
    bool ok = value && CFGetTypeID(value) == CFStringGetTypeID() &&
              CFStringGetCString(static_cast<CFStringRef>(value), name, sizeof(name), kCFStringEncodingASCII);
    if (value)
        CFRelease(value);
    return ok ? QByteArray(name) : QByteArray();
}

// Return a panel reason on failure. Only a single ordinary MBR/FAT32 partition
// is supported; layered storage needs a different mount-to-media mapping.
inline const char* check(libusb_device* device, uint64_t& partitionID)
{
    qint64 session = static_cast<qint64>(libusb_get_session_data(device));
    if (!session)
        return "disk_unknown";
    CFNumberRef number = CFNumberCreate(nullptr, kCFNumberSInt64Type, &session);
    CFMutableDictionaryRef match = IOServiceMatching("IOUSBHostDevice");
    if (!number || !match) {
        if (number) CFRelease(number);
        if (match) CFRelease(match);
        return "disk_unknown";
    }
    const void* keys[] = {CFSTR("sessionID")};
    const void* values[] = {number};
    CFDictionaryRef properties = CFDictionaryCreate(nullptr, keys, values, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(number);
    if (!properties) {
        CFRelease(match);
        return "disk_unknown";
    }
    CFDictionarySetValue(match, CFSTR("IOPropertyMatch"), properties);
    CFRelease(properties);
    io_service_t usb = IOServiceGetMatchingService(kIOMainPortDefault, match);
    if (!usb)
        return "disk_unknown";
    io_iterator_t children = IO_OBJECT_NULL;
    kern_return_t result = IORegistryEntryCreateIterator(usb, kIOServicePlane,
            kIORegistryIterateRecursively, &children);
    IOObjectRelease(usb);
    if (result != KERN_SUCCESS)
        return "disk_unknown";

    QByteArray disk, partition;
    bool reportedOpen = false;
    bool supported = true;
    while (io_registry_entry_t entry = IOIteratorNext(children)) {
        if (IOObjectConformsTo(entry, "IOMedia")) {
            const QByteArray name = bsdName(entry);
            if (name.isEmpty()) {
                supported = false;
            } else if (disk.isEmpty() && propertyEquals(entry, CFSTR("Whole"), kCFBooleanTrue) &&
                       propertyEquals(entry, CFSTR("Content"), CFSTR("FDisk_partition_scheme"))) {
                disk = name;
            } else if (partition.isEmpty() && propertyEquals(entry, CFSTR("Whole"), kCFBooleanFalse) &&
                       (propertyEquals(entry, CFSTR("Content"), CFSTR("Windows_FAT_32")) ||
                        propertyEquals(entry, CFSTR("Content"), CFSTR("DOS_FAT_32")))) {
                if (IORegistryEntryGetRegistryEntryID(entry, &partitionID) != KERN_SUCCESS)
                    supported = false;
                partition = name;
                reportedOpen = propertyEquals(entry, CFSTR("Open"), kCFBooleanTrue);
            } else {
                supported = false;
            }
        }
        IOObjectRelease(entry);
    }
    supported = supported && IOIteratorIsValid(children);
    IOObjectRelease(children);
    if (!supported || disk.isEmpty() || partition != disk + "s1")
        return "disk_unknown";

    int count = getfsstat(nullptr, 0, MNT_NOWAIT);
    if (count < 1)
        return "disk_unknown";
    QVector<struct statfs> mounts(count + 1);
    count = getfsstat(mounts.data(), static_cast<int>(mounts.size() * sizeof(struct statfs)), MNT_NOWAIT);
    if (count < 1 || count >= mounts.size())
        return "disk_unknown";
    for (int i = 0; i < count; ++i) {
        const QByteArray source(mounts[i].f_mntfromname);
        if (source == "/dev/" + partition || source == "/dev/" + disk) {
            qInfo() << "USB: storage mount found:" << source << mounts[i].f_mntonname;
            return "disk_mounted";
        }
    }
    if (reportedOpen) {
        qInfo() << "USB: partition has no mount but IOMedia reports Open=Yes:" << partition;
        return "disk_busy";
    }
    return nullptr;
}

struct UnmountResult {
    bool done = false;
    DAReturn status = kDAReturnSuccess;
};

inline void unmountCompleted(DADiskRef, DADissenterRef dissenter, void* context)
{
    auto* result = static_cast<UnmountResult*>(context);
    result->status = dissenter ? DADissenterGetStatus(dissenter) : kDAReturnSuccess;
    result->done = true;
}

inline const char* unmountPartition(uint64_t partitionID, const std::atomic<bool>& stop)
{
    // Registry IDs identify this media object even if a BSD disk number is reused.
    io_service_t media = IOServiceGetMatchingService(kIOMainPortDefault,
                                                      IORegistryEntryIDMatching(partitionID));
    if (!media)
        return "lost";

    DASessionRef session = DASessionCreate(nullptr);
    DADiskRef disk = session ? DADiskCreateFromIOMedia(nullptr, session, media) : nullptr;
    IOObjectRelease(media);
    if (!disk) {
        if (session) CFRelease(session);
        return "disk_unknown";
    }

    // Only this worker thread runs this private mode and delivers the callback.
    CFRunLoopRef loop = CFRunLoopGetCurrent();
    CFStringRef mode = CFSTR("GorizontUSBUnmount");
    UnmountResult result;
    DASessionScheduleWithRunLoop(session, loop, mode);
    if (!stop) {
        DADiskUnmount(disk, kDADiskUnmountOptionDefault, unmountCompleted, &result);
        QElapsedTimer elapsed;
        elapsed.start();
        while (!result.done && !stop && elapsed.elapsed() < 30000)
            CFRunLoopRunInMode(mode, 0.1, true);
    }
    DASessionUnscheduleFromRunLoop(session, loop, mode);
    CFRelease(disk);
    CFRelease(session);
    if (stop)
        return "detached";
    if (!result.done || result.status != kDAReturnSuccess) {
        qWarning() << "USB: unmount did not complete successfully; callback:"
                   << result.done << "Disk Arbitration status:" << result.status;
        return "disk_unmount_failed";
    }
    return nullptr;
}

inline const char* prepare(libusb_device* device, const std::atomic<bool>& stop)
{
    uint64_t partitionID = 0;
    const char* reason = check(device, partitionID);
    if (stop)
        return "detached";
    if (!reason || QByteArray(reason) != "disk_mounted")
        return reason;

    reason = unmountPartition(partitionID, stop);
    if (reason)
        return reason;

    uint64_t currentID = 0;
    reason = check(device, currentID);
    if (currentID != partitionID)
        return "disk_unknown";
    return reason;
}

}

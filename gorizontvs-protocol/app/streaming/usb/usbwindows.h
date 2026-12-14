#pragma once

#include <QList>
#include <QString>

#include <atomic>

// What only Windows knows about a USB device. Asked from the system and never from the
// device: with UsbDk, opening a device is taking it away from the system.
//
// A device is told from the others by what it is and by the port it is plugged into.
namespace UsbWindows {

// What the device said it is when it was plugged in, or how the system calls it. Empty when
// the system does not know such a device
QString name(quint16 vendor, quint16 product, int port);

// Whether the driver the system has for the device is one libusb works with by itself:
// WinUSB, or libusbK, or libusb-win32
bool hasGenericDriver(quint16 vendor, quint16 product, int port);

// Whether there is a UsbDk for this computer: there is none for Windows on ARM
bool usbDkExists();

// The volumes of a drive, kept away from the system while the drive is being taken: what
// the system has not written yet is written, and nothing is mounted when the drive goes
class Volumes
{
public:
    Volumes() = default;
    ~Volumes();

    Volumes(const Volumes&) = delete;
    Volumes& operator=(const Volumes&) = delete;

    // nullptr when the drive may be taken, or why it may not:
    //   disk_unknown         there are several such drives and they cannot be told apart
    //   disk_unmount_failed  a file or a folder of the drive is open, or the system does
    //                        not let the volume go
    const char* take(quint16 vendor, quint16 product, int port, const std::atomic<bool>& stop);

    // Gives back what was not taken with the drive
    void release();

private:
    QList<void*> m_Handles;
};

}

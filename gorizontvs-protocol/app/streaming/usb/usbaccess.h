#pragma once

#include <QString>
#include <QStringList>

#include <atomic>

class QProcess;

// Asks the system for access to a USB device this user may not open.
//
// Linux only. The work is done by the helper that comes with the SPICE client of GorizontVS:
// a small program with the rights of root that, when the policy of the system allows it to
// this user (asking for a password if the policy says so), lets the user open the device
// for as long as the helper is running.
//
// Lives in one thread, the one that created it.
class UsbAccess
{
public:
    enum Result {
        Granted,
        Canceled,
        Refused,
        Unavailable
    };

    UsbAccess();
    ~UsbAccess();

    // Waits for the answer, which is the time the user needs to type a password, unless
    // stop becomes true
    Result grant(int bus, int address, const std::atomic<bool>& stop);

    // Takes the access back. The device has to be closed by then
    void release();

    // For the tests: the programs to try instead of the ones the packages install
    static void setHelpers(const QStringList& helpers);

private:
    UsbAccess(const UsbAccess&) = delete;
    UsbAccess& operator=(const UsbAccess&) = delete;

    QProcess* m_Helper;
};

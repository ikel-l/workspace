#pragma once

#include "usbdevice.h"
#include "usblist.h"
#include "usbsettings.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QThread>

#include <atomic>
#include <condition_variable>
#include <chrono>
#include <functional>
#include <mutex>

struct libusb_context;
class UsbRedirector;
class UsbEventThread;

// A USB device of this computer and what is going on with it
struct UsbEntry
{
    enum State {
        // With this computer
        Idle,
        // On its way to the virtual machine
        Starting,
        // With the virtual machine
        Attached
    };

    UsbDevice device;
    State state = Idle;

    // The rules let it be redirected
    bool allowed = false;

    // Where its file systems are mounted: not redirected until they are unmounted
    QStringList mounted;

    // Why it is not with the virtual machine although somebody wanted it to be: one of the
    // reasons of UsbRedirector, or
    //   denied    the rules do not allow it
    //   mounted   a file system that lives on it is in use
    //   no_slot   the virtual machine cannot take more devices at the same time
    //   guest_silent  on its way for long: the machine was given the device and the
    //                 system inside it does not see it
    // Empty when nothing went wrong
    QString reason;
};

// Redirects USB devices of this computer to the virtual machine: knows which devices there
// are, which of them may be redirected, and how many the machine can take.
//
// Works in a thread of its own; everything public is safe to call from any thread and
// returns at once.
class UsbManager : public QThread
{
public:
    explicit UsbManager(const UsbSettings& settings, UsbSystemInfo* info = nullptr);
    ~UsbManager() override;

    // False when the USB devices of this computer cannot be worked with at all
    bool begin();

    // Gives every device back and waits until it is done
    void end();

    // Whether the user works with the stream window. A device plugged in while the user
    // works with something else stays with this computer
    void setFocused(bool focused);

    QList<UsbEntry> devices();
    int slotCount() const;
    int freeSlotCount();

    // By UsbDevice::id(). What comes of it is seen in devices()
    void attach(const QString& id);
    void detach(const QString& id);

    // Called from the thread of the manager whenever devices() changes
    void setListener(const std::function<void()>& listener);

    // How long the devices are not listed after one of them was taken or given back where
    // that plugs it in anew (see settling()). For the tests
    static void setSettleTime(int ms);

protected:
    void run() override;

private:
    struct Item
    {
        UsbEntry entry;
        UsbRedirector* redirector = nullptr;
        int slot = -1;
        // The machine was given the device
        bool arrived = false;
    };

    struct Leaving
    {
        UsbRedirector* redirector;
        int slot;
    };

    struct Command
    {
        bool attach;
        QString id;
    };

    Item* find(const QString& id);
    void refresh(const QList<UsbDevice>& devices, bool first);
    void reap();
    void moved();
    bool settling();
    enum class Request { Automatic, Manual };
    void redirect(Item& item, Request request);
    int takeSlot();
    void changed();

    UsbSettings m_Settings;
    UsbSystemInfo* m_Info;
    UsbSystemInfo m_OwnInfo;

    libusb_context* m_Context;
    UsbEventThread* m_Events;
    UsbLister* m_Lister;

    std::mutex m_Lock;
    std::condition_variable m_Wake;
    bool m_Stopping;
    QList<Command> m_Commands;
    std::function<void()> m_Listener;

    // The rest is guarded by the lock where the public functions read it, and changed by
    // the thread of the manager only
    QList<Item> m_Items;
    QList<Leaving> m_Leaving;
    QList<qint64> m_SlotFreed;
    QList<bool> m_SlotBusy;
    qint64 m_Tick;
    bool m_Changed;
    std::chrono::steady_clock::time_point m_QuietUntil;

    std::atomic<bool> m_Focused;
};

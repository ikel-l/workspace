#include "usbmanager.h"
#include "usbredirector.h"
#ifdef Q_OS_WIN
#include "usbwindows.h"
#endif

#include <QtDebug>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <libusb.h>

#include <chrono>

// How often what the redirectors do is looked at, and how often the devices are listed
#define USB_STEP_MS 200
// Often enough to take a drive that was just plugged in before the system mounts it
#define USB_LIST_EVERY 2
// What a device needs to be back after it was plugged in anew by being taken or given back
#define USB_SETTLE_MS 2000

static std::atomic<int> s_SettleMs(USB_SETTLE_MS);

void UsbManager::setSettleTime(int ms)
{
    s_SettleMs = ms;
}

class UsbEventThread : public QThread
{
public:
    explicit UsbEventThread(libusb_context* context)
        : m_Context(context),
          m_Stop(false)
    {
        setObjectName(QStringLiteral("USB events"));
    }

    void stop()
    {
        m_Stop = true;
        wait();
    }

protected:
    void run() override
    {
        while (!m_Stop) {
            timeval wait = {0, 100000};
            if (libusb_handle_events_timeout_completed(m_Context, &wait, nullptr) != 0) {
                // Not to spin when something is wrong for good
                QThread::msleep(100);
            }
        }
    }

private:
    libusb_context* m_Context;
    std::atomic<bool> m_Stop;
};

UsbManager::UsbManager(const UsbSettings& settings, UsbSystemInfo* info)
    : m_Settings(settings),
      m_Info(info != nullptr ? info : &m_OwnInfo),
      m_Context(nullptr),
      m_Events(nullptr),
      m_Lister(nullptr),
      m_Stopping(false),
      m_Tick(0),
      m_Changed(false),
      m_Focused(false)
{
    setObjectName(QStringLiteral("USB"));

    for (int i = 0; i < m_Settings.ports.size(); i++) {
        m_SlotBusy.append(false);
        m_SlotFreed.append(0);
    }
}

UsbManager::~UsbManager()
{
    end();
}

bool UsbManager::begin()
{
    if (m_Context != nullptr) {
        return true;
    }

    int err = libusb_init(&m_Context);
    if (err != 0) {
        qWarning() << "USB: devices are not redirected, libusb does not start:" << libusb_error_name(err);
        m_Context = nullptr;
        return false;
    }

#ifdef Q_OS_WIN
    // UsbDk takes a device away from the driver Windows has for it and gives it back
    // afterwards. Without it libusb works only with the devices that have the WinUSB driver,
    // which drives, tokens, scanners and cameras do not. Asked for before the devices are
    // listed for the first time: the two ways do not know the devices of each other
    if (libusb_has_capability(LIBUSB_CAP_HAS_HOTPLUG)) {
        qWarning() << "USB: this libusb watches the devices by itself and cannot be used with UsbDk:"
                   << "take the build of libusb that is not the hotplug one";
    }
    else {
        err = libusb_set_option(m_Context, LIBUSB_OPTION_USE_USBDK);
        m_Info->setCaptures(err == 0);
        if (err == 0) {
            qInfo() << "USB: devices are taken from Windows with UsbDk";
        }
        else if (!UsbWindows::usbDkExists()) {
            m_Info->setCaptureMissing(QStringLiteral("windows"));
            qWarning() << "USB: there is no UsbDk for Windows on ARM:"
                       << "only the devices that have the WinUSB driver can be redirected";
        }
        else {
            qWarning() << "USB: UsbDk is not installed (" << libusb_error_name(err) << "):"
                       << "only the devices that have the WinUSB driver can be redirected";
        }
    }
#endif

    m_Lister = new UsbLister(m_Context, m_Info);
    m_Events = new UsbEventThread(m_Context);
    m_Events->start();
    start();
    return true;
}

void UsbManager::end()
{
    if (m_Context == nullptr) {
        return;
    }

    {
        std::unique_lock<std::mutex> locker(m_Lock);
        m_Stopping = true;
        m_Wake.notify_all();
    }
    wait();

    m_Events->stop();
    delete m_Events;
    m_Events = nullptr;

    delete m_Lister;
    m_Lister = nullptr;

    libusb_exit(m_Context);
    m_Context = nullptr;
}

void UsbManager::setFocused(bool focused)
{
    m_Focused = focused;
}

QList<UsbEntry> UsbManager::devices()
{
    std::unique_lock<std::mutex> locker(m_Lock);

    QList<UsbEntry> entries;
    for (const Item& item : m_Items) {
        entries.append(item.entry);
    }
    return entries;
}

int UsbManager::slotCount() const
{
    return m_Settings.ports.size();
}

int UsbManager::freeSlotCount()
{
    std::unique_lock<std::mutex> locker(m_Lock);
    return m_SlotBusy.count(false);
}

void UsbManager::attach(const QString& id)
{
    std::unique_lock<std::mutex> locker(m_Lock);
    m_Commands.append(Command{true, id});
    m_Wake.notify_all();
}

void UsbManager::detach(const QString& id)
{
    std::unique_lock<std::mutex> locker(m_Lock);
    m_Commands.append(Command{false, id});
    m_Wake.notify_all();
}

void UsbManager::setListener(const std::function<void()>& listener)
{
    std::unique_lock<std::mutex> locker(m_Lock);
    m_Listener = listener;
}

UsbManager::Item* UsbManager::find(const QString& id)
{
    for (Item& item : m_Items) {
        if (item.entry.device.id() == id) {
            return &item;
        }
    }
    return nullptr;
}

// The slot that has been free for the longest time: the virtual machine may still be busy
// with the device that has just left another one
int UsbManager::takeSlot()
{
    int slot = -1;
    for (int i = 0; i < m_SlotBusy.size(); i++) {
        if (!m_SlotBusy[i] && (slot < 0 || m_SlotFreed[i] < m_SlotFreed[slot])) {
            slot = i;
        }
    }
    if (slot >= 0) {
        m_SlotBusy[slot] = true;
    }
    return slot;
}

// With the lock held
void UsbManager::redirect(Item& item, Request request)
{
    UsbEntry& entry = item.entry;
    if (entry.state != UsbEntry::Idle) {
        return;
    }
    m_Changed = true;

    if (!entry.allowed) {
        entry.reason = QStringLiteral("denied");
        return;
    }

    entry.mounted = m_Info->mountPoints(entry.device);
    if (!entry.mounted.isEmpty()) {
        entry.reason = QStringLiteral("mounted");
        qInfo().noquote() << "USB:" << entry.device.label() << "stays with this computer, it is mounted at"
                          << entry.mounted.join(QStringLiteral(", "));
        return;
    }

    libusb_device* handle = m_Lister->find(entry.device);
    if (handle == nullptr) {
        entry.reason = QStringLiteral("lost");
        return;
    }

    if (m_Info->kind() == UsbSystemInfo::Mac && request == Request::Automatic &&
            (entry.device.mayBeStorage() || UsbLister::hasDriver(handle))) {
        libusb_unref_device(handle);
        entry.reason = entry.device.mayBeStorage() ? QStringLiteral("system") : QStringLiteral("driver");
        qInfo().noquote() << "USB:" << entry.device.label() << "stays with this computer, the system works with it:"
                          << "it is redirected when it is asked for in the panel";
        return;
    }

    // A drive is unmounted to be taken there: only when the user asks for it
    if (m_Info->kind() == UsbSystemInfo::Windows && request == Request::Automatic && entry.device.mayBeStorage()) {
        libusb_unref_device(handle);
        if (m_Info->captures()) {
            entry.reason = QStringLiteral("system");
            qInfo().noquote() << "USB:" << entry.device.label() << "stays with this computer, it may be a drive:"
                              << "it is redirected when it is asked for in the panel";
        }
        else {
            // And Windows has a driver for every drive
            entry.reason = m_Info->captureMissing();
        }
        return;
    }

    int slot = takeSlot();
    if (slot < 0) {
        libusb_unref_device(handle);
        entry.reason = QStringLiteral("no_slot");
        qInfo().noquote() << "USB:" << entry.device.label() << "stays with this computer, the virtual machine takes"
                          << m_SlotBusy.size() << "device(s) at the same time";
        return;
    }

    qInfo().noquote() << "USB: redirecting" << entry.device.described() << "to slot" << slot + 1;

    item.slot = slot;
    item.redirector = new UsbRedirector(m_Context, handle, entry.device, m_Settings.ports[slot], m_Info->captures());
    libusb_unref_device(handle);
    entry.state = UsbEntry::Starting;
    entry.reason.clear();
    item.redirector->start();
    moved();
}

// With the lock held: a device has set off to the virtual machine or back, or has arrived
void UsbManager::moved()
{
    if (m_Info->captures()) {
        m_QuietUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(s_SettleMs.load());
    }
}

// With the lock held. True while the list of the devices is not to be believed.
//
// UsbDk takes a device from Windows, and gives it back, by plugging it in anew. For a moment
// the device is not there, and it would be told to be unplugged and then, when it is back,
// taken for a new one and redirected again. So the devices are not listed while one of
// them is on its way, and for a while after
bool UsbManager::settling()
{
    bool moving = !m_Leaving.isEmpty();
    for (const Item& item : m_Items) {
        if (item.redirector == nullptr) {
            continue;
        }
        // A device the machine was given is there, whether the machine works with it or not
        UsbRedirector::Phase phase = item.redirector->phase();
        if (phase == UsbRedirector::Starting || phase == UsbRedirector::Finished || item.redirector->stopping()) {
            moving = true;
        }
    }

    if (moving) {
        moved();
    }
    return moving || std::chrono::steady_clock::now() < m_QuietUntil;
}

// With the lock held
void UsbManager::reap()
{
    for (Item& item : m_Items) {
        if (item.redirector == nullptr) {
            continue;
        }

        UsbRedirector::Phase phase = item.redirector->phase();
        if (phase != UsbRedirector::Starting && phase != UsbRedirector::Finished && !item.arrived) {
            item.arrived = true;
            moved();
        }

        if (phase == UsbRedirector::Attached && item.entry.state == UsbEntry::Starting) {
            item.entry.state = UsbEntry::Attached;
            item.entry.reason.clear();
            m_Changed = true;
            qInfo().noquote() << "USB:" << item.entry.device.label() << "is with the virtual machine";
        }
        else if (phase == UsbRedirector::Offered && item.entry.reason.isEmpty() && item.redirector->unanswered()) {
            // QEMU has the device and the system inside the machine never asked what it is.
            // The device is left there: that system may be busy starting, and the user may
            // take the device back in the panel
            item.entry.reason = QStringLiteral("guest_silent");
            m_Changed = true;
            qWarning().noquote() << "USB:" << item.entry.device.label() << "was given to slot" << item.slot + 1
                                 << "and the virtual machine has not asked anything of it: it does not see the device."
                                 << "When that goes on, the USB of the machine is stuck and the machine is to be restarted";
        }
        else if (phase == UsbRedirector::Finished) {
            QString reason = item.redirector->reason();
            if (reason == QLatin1String("usbdk")) {
                reason = m_Info->captureMissing();
            }
            qInfo().noquote() << "USB:" << item.entry.device.label() << "is back with this computer:" << reason;

            item.redirector->wait();
            delete item.redirector;
            item.redirector = nullptr;
            item.arrived = false;
            moved();

            m_SlotBusy[item.slot] = false;
            m_SlotFreed[item.slot] = m_Tick;
            item.slot = -1;

            item.entry.state = UsbEntry::Idle;
            item.entry.reason = reason == QLatin1String("detached") ? QString() : reason;
            m_Changed = true;
        }
    }

    // Those of the devices that are gone
    for (int i = m_Leaving.size() - 1; i >= 0; i--) {
        if (m_Leaving[i].redirector->phase() == UsbRedirector::Finished) {
            m_Leaving[i].redirector->wait();
            delete m_Leaving[i].redirector;
            m_SlotBusy[m_Leaving[i].slot] = false;
            m_SlotFreed[m_Leaving[i].slot] = m_Tick;
            m_Leaving.removeAt(i);
            m_Changed = true;
            moved();
        }
    }
}

// With the lock held
void UsbManager::refresh(const QList<UsbDevice>& devices, bool first)
{

    QList<Item> items;
    QList<int> fresh;
    QList<int> kept;
    for (const UsbDevice& device : devices) {
        int known = -1;
        for (int i = 0; i < m_Items.size() && known < 0; i++) {
            const UsbDevice& other = m_Items[i].entry.device;
            if (other.id() == device.id() && other.ids() == device.ids()) {
                known = i;
            }
        }

        if (known >= 0) {
            kept.append(known);
            items.append(m_Items[known]);
        }
        else {
            Item item;
            item.entry.device = device;
            item.entry.allowed = m_Settings.allows(device);

            // Told at once there, not only when the device is asked for
            bool system = false;
            if (item.entry.allowed && m_Info->kind() == UsbSystemInfo::Mac) {
                libusb_device* handle = m_Lister->find(device);
                if (handle != nullptr) {
                    system = UsbLister::hasDriver(handle);
                    libusb_unref_device(handle);
                }
            }
            if (system) {
                item.entry.reason = device.mayBeStorage() ? QStringLiteral("system") : QStringLiteral("driver");
            }
            // Never opened to be asked there: with UsbDk that would take it from the system
            if (item.entry.allowed && m_Info->kind() == UsbSystemInfo::Windows) {
                if (!m_Info->captures()) {
                    // Without UsbDk what Windows has a driver of its own for stays there
                    if (!m_Info->opensWithoutCapture(device)) {
                        item.entry.reason = m_Info->captureMissing();
                    }
                }
                else if (device.mayBeStorage()) {
                    item.entry.reason = QStringLiteral("system");
                }
            }
            fresh.append(items.size());
            items.append(item);
            m_Changed = true;
            qInfo().noquote() << "USB: found" << device.described()
                              << (!item.entry.allowed ? "(may not be redirected)"
                                  : item.entry.reason.isEmpty() ? "(may be redirected)"
                                  : "(stays with this computer until it is asked for)");
        }

        UsbEntry& entry = items.last().entry;
        if (entry.state == UsbEntry::Idle && entry.allowed) {
            QStringList mounted = m_Info->mountPoints(device);
            if (mounted != entry.mounted) {
                entry.mounted = mounted;
                m_Changed = true;
            }
            if (mounted.isEmpty() && entry.reason == QLatin1String("mounted")) {
                entry.reason.clear();
            }
        }
    }

    // What is left was unplugged. A slot is free when its redirector is done
    for (int i = 0; i < m_Items.size(); i++) {
        if (kept.contains(i)) {
            continue;
        }
        m_Changed = true;
        qInfo().noquote() << "USB:" << m_Items[i].entry.device.label() << "was unplugged";
        if (m_Items[i].redirector != nullptr) {
            m_Items[i].redirector->stop("lost");
            m_Leaving.append(Leaving{m_Items[i].redirector, m_Items[i].slot});
        }
    }

    m_Items = items;

    if (first ? m_Settings.existing : (m_Settings.fresh && m_Focused)) {
        for (int index : fresh) {
            if (m_Items[index].entry.allowed) {
                redirect(m_Items[index], Request::Automatic);
            }
        }
    }
}

void UsbManager::changed()
{
    std::function<void()> listener;
    {
        std::unique_lock<std::mutex> locker(m_Lock);
        if (!m_Changed) {
            return;
        }
        m_Changed = false;
        listener = m_Listener;
    }
    if (listener) {
        listener();
    }
}

void UsbManager::run()
{
    qInfo() << "USB:" << m_Settings.ports.size() << "slot(s);"
            << "devices that are plugged in are" << (m_Settings.existing ? "redirected," : "left alone,")
            << "new ones are" << (m_Settings.fresh ? "redirected" : "left alone");

    bool first = true;
    for (;;) {
        // Without the lock: a device may be asked for its name, and those who want to know
        // what the devices are must not wait for it
        QList<UsbDevice> devices;
        bool listing = m_Tick % USB_LIST_EVERY == 0;
        if (listing && m_Info->captures()) {
            std::unique_lock<std::mutex> locker(m_Lock);
            listing = !settling();
        }
        bool listed = listing && m_Lister->list(devices);

        {
            std::unique_lock<std::mutex> locker(m_Lock);
            if (m_Stopping) {
                break;
            }

            // Before the redirectors that are over are forgotten: a device may have set
            // off while the devices were listed
            if (listing && m_Info->captures() && settling()) {
                listing = false;
            }
            reap();
            if (listing) {
                if (listed) {
                    refresh(devices, first);
                    // Only what has been seen once is what was there before
                    first = false;
                }
            }

            while (!m_Commands.isEmpty()) {
                Command command = m_Commands.takeFirst();
                Item* item = find(command.id);
                if (item == nullptr) {
                    continue;
                }
                if (command.attach) {
                    redirect(*item, Request::Manual);
                }
                else if (item->redirector != nullptr) {
                    item->redirector->stop();
                }
            }
            m_Tick++;
        }

        changed();

        std::unique_lock<std::mutex> locker(m_Lock);
        if (!m_Stopping && m_Commands.isEmpty()) {
            m_Wake.wait_for(locker, std::chrono::milliseconds(USB_STEP_MS));
        }
    }

    // Every device goes back to this computer
    QList<UsbRedirector*> redirectors;
    {
        std::unique_lock<std::mutex> locker(m_Lock);
        for (const Leaving& leaving : m_Leaving) {
            redirectors.append(leaving.redirector);
        }
        m_Leaving.clear();
        for (Item& item : m_Items) {
            if (item.redirector != nullptr) {
                redirectors.append(item.redirector);
                item.redirector = nullptr;
                item.slot = -1;
                item.entry.state = UsbEntry::Idle;
            }
        }
    }
    for (UsbRedirector* redirector : redirectors) {
        redirector->stop();
    }
    for (UsbRedirector* redirector : redirectors) {
        redirector->wait();
        qInfo().noquote() << "USB:" << redirector->device().label() << "is back with this computer";
        delete redirector;
    }
}

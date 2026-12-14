#pragma once

#include "usbdevice.h"

#include <QString>
#include <QThread>

#include <atomic>

struct libusb_context;
struct libusb_device;
struct usbredirhost;

// Tells whether the system inside the virtual machine has seen a device. QEMU takes a
// device at its word and says so to nobody; a system that sees the device asks for what
// it is at once. So what the machine says is followed as far as to tell one packet from
// another: QEMU greets, tells which devices it takes, may refuse one and confirms that
// one was taken away, all by itself, and everything else is asked by that system.
class UsbGuestWatch
{
public:
    // What came from the machine, in the pieces it came in
    void hear(const quint8* data, int size);

    // True when it is not known that the system inside the machine has NOT seen the device
    bool asked() const
    {
        return m_Asked;
    }

private:
    quint8 m_Header[16] = {};
    int m_HeaderSize = 12;
    int m_Have = 0;
    quint32 m_Type = 0;
    quint32 m_Left = 0;
    quint32 m_At = 0;
    quint32 m_Caps = 0;
    bool m_Body = false;
    bool m_Asked = false;
};

// Gives one USB device of this computer to the virtual machine: speaks usbredir, what QEMU
// understands, through one TCP port on 127.0.0.1, the local end of a tunnel to a USB
// redirection slot of the machine.
//
// The work is done in a thread of its own, which is the only one that reads what the machine
// says. What the device says is written by whoever has it: this thread or the one that
// handles the events of libusb.
class UsbRedirector : public QThread
{
public:
    enum Phase {
        // Getting the device and the machine together
        Starting,
        // The machine was given the device and has not asked anything of it yet
        Offered,
        // The machine works with the device
        Attached,
        // Over, the device is back; reason() tells why
        Finished
    };

    // Takes a reference to the device, which is released when the work is over.
    //
    // capture: opening the device is taking it away from the system and from the driver the
    // system has for it, as UsbDk does on Windows. Such a device is opened last, when the
    // virtual machine is there to take it, and a drive is unmounted before that
    UsbRedirector(libusb_context* context, libusb_device* handle, const UsbDevice& device, quint16 port,
                  bool capture = false);
    ~UsbRedirector() override;

    // Asks to give the device back. Returns at once; the thread ends shortly after
    void stop(const char* reason = "detached");

    Phase phase() const
    {
        return static_cast<Phase>(m_Phase.load());
    }

    // The machine was given the device a while ago and still has not asked anything of it:
    // it does not see the device. So does a machine whose USB is stuck
    bool unanswered() const;

    // Asked to give the device back, which may not be done yet
    bool stopping() const
    {
        return m_Stop;
    }

    // Set once the phase is Finished:
    //   detached   asked to
    //   access     this user may not open the device
    //   canceled   the user did not let the system give the access
    //   open       the device cannot be opened
    //   slot       no connection to the slot, or it was closed
    //   no_answer  the machine is silent
    //   claim      the system or another program does not let the device go
    //   rejected   the machine does not take such devices
    //   lost       the device is gone or stopped working
    //   usbdk      Windows has a driver of its own for the device, and UsbDk, which takes
    //              such a device from it, is not installed
    //   error      anything else
    QString reason() const
    {
        const QString reason = QString::fromLatin1(m_Reason.load());
        if (reason == QLatin1String("claim")) {
            return QStringLiteral("claim:%1").arg(m_ClaimStatus.load());
        }
        return reason;
    }

    const UsbDevice& device() const
    {
        return m_Device;
    }

    // For the tests: how long the virtual machine is waited for
    static void setPeerWait(int ms);

    // For the tests: how long the virtual machine may take to ask for a device it was given
    static void setGuestWait(int ms);

protected:
    void run() override;

private:
    bool openDevice(struct libusb_device_handle** handle, class UsbAccess& access);
    bool connectSlot();
    bool waitForPeer();
    bool readyToClaim(struct libusb_device_handle** handle, class UsbAccess& access);
    void finish(const char* reason);

    static void logCb(void* priv, int level, const char* message);
    static int readCb(void* priv, uint8_t* data, int count);
    static int writeCb(void* priv, uint8_t* data, int count);
    static void flushCb(void* priv);

    libusb_context* m_Context;
    libusb_device* m_Handle;
    UsbDevice m_Device;
    quint16 m_Port;
    bool m_Capture;

    std::atomic<usbredirhost*> m_Host;
    qintptr m_Socket;

    std::atomic<bool> m_Stop;
    std::atomic<int> m_Phase;
    std::atomic<int> m_ClaimStatus{0};
    std::atomic<const char*> m_Reason;
    std::atomic<const char*> m_StopReason;
    std::atomic<bool> m_PeerSpoke;
    std::atomic<bool> m_SocketFailed;
    std::atomic<bool> m_Backlog;

    // Touched by the thread of the redirector only
    UsbGuestWatch m_Watch;
    std::atomic<bool> m_GuestAsked;
    std::atomic<qint64> m_OfferedAt;
};

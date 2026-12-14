#ifdef _WIN32
// Before everything that brings windows.h, which brings the sockets of the old kind
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "usbredirector.h"
#include "usbaccess.h"

#include <QElapsedTimer>
#include <QtDebug>

#include <libusb.h>
#include <usbredirhost.h>
#ifdef Q_OS_MACOS
#include "macstorage.h"
#endif

#ifdef Q_OS_WIN
#include "usbwindows.h"
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <chrono>
#include <mutex>

// QEMU greets whoever connects to a slot at once; the way there is a tunnel
#define USB_PEER_WAIT_MS 15000

// A machine that sees a device asks for what it is within a second
#define USB_GUEST_WAIT_MS 10000

// No packet of usbredir is longer
#define USB_PACKET_MOST (129u * 1024 * 1024)

#define USB_CONNECT_WAIT_MS 5000
#define USB_POLL_MS 20

// What the system needs to make the access it has just given work
#define USB_OPEN_ATTEMPTS 10
#define USB_OPEN_DELAY_MS 100

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static std::atomic<int> s_PeerWaitMs(USB_PEER_WAIT_MS);
static std::atomic<int> s_GuestWaitMs(USB_GUEST_WAIT_MS);

static qint64 nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
}

// The sockets of Windows are the same ones called differently
#ifdef Q_OS_WIN
typedef SOCKET UsbSocket;

static bool socketValid(UsbSocket fd)
{
    return fd != INVALID_SOCKET;
}

// "Not now, ask again"
static bool socketBusy()
{
    int error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINTR;
}

static bool socketConnecting()
{
    int error = WSAGetLastError();
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
}

// Never waits, and is not handed down to the programs started from this one
static void socketSetUp(UsbSocket fd)
{
    u_long on = 1;
    ioctlsocket(fd, FIONBIO, &on);
    SetHandleInformation(reinterpret_cast<HANDLE>(fd), HANDLE_FLAG_INHERIT, 0);
}

// True when there is something to read, or room to write, or the socket has failed
static bool socketWait(UsbSocket fd, bool toRead, bool toWrite, int ms)
{
    fd_set readable;
    fd_set writable;
    fd_set failed;
    FD_ZERO(&readable);
    FD_ZERO(&writable);
    FD_ZERO(&failed);
    if (toRead) {
        FD_SET(fd, &readable);
    }
    if (toWrite) {
        FD_SET(fd, &writable);
    }
    // Where a connection that could not be made is told
    FD_SET(fd, &failed);

    timeval wait = {ms / 1000, (ms % 1000) * 1000};
    return select(0, &readable, &writable, &failed, &wait) > 0;
}

static void socketClose(UsbSocket fd)
{
    closesocket(fd);
}
#else
typedef int UsbSocket;

static bool socketValid(UsbSocket fd)
{
    return fd >= 0;
}

static bool socketBusy()
{
    return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}

static bool socketConnecting()
{
    return errno == EINPROGRESS;
}

static void socketSetUp(UsbSocket fd)
{
    fcntl(fd, F_SETFD, fcntl(fd, F_GETFD) | FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

static bool socketWait(UsbSocket fd, bool toRead, bool toWrite, int ms)
{
    pollfd waited = {fd, static_cast<short>((toRead ? POLLIN : 0) | (toWrite ? POLLOUT : 0)), 0};
    return poll(&waited, 1, ms) > 0;
}

static void socketClose(UsbSocket fd)
{
    ::close(fd);
}
#endif

void UsbRedirector::setPeerWait(int ms)
{
    s_PeerWaitMs = ms;
}

void UsbRedirector::setGuestWait(int ms)
{
    s_GuestWaitMs = ms;
}

bool UsbRedirector::unanswered() const
{
    return m_Phase == Offered && nowMs() - m_OfferedAt >= s_GuestWaitMs;
}

static void* allocLock()
{
    return new std::mutex();
}

static void lockLock(void* lock)
{
    static_cast<std::mutex*>(lock)->lock();
}

static void unlockLock(void* lock)
{
    static_cast<std::mutex*>(lock)->unlock();
}

static void freeLock(void* lock)
{
    delete static_cast<std::mutex*>(lock);
}

UsbRedirector::UsbRedirector(libusb_context* context, libusb_device* handle, const UsbDevice& device, quint16 port,
                             bool capture)
    : m_Context(context),
      m_Handle(libusb_ref_device(handle)),
      m_Device(device),
      m_Port(port),
      m_Capture(capture),
      m_Host(nullptr),
      m_Socket(-1),
      m_Stop(false),
      m_Phase(Starting),
      m_Reason(""),
      m_StopReason(nullptr),
      m_PeerSpoke(false),
      m_SocketFailed(false),
      m_Backlog(false),
      m_GuestAsked(false),
      m_OfferedAt(0)
{
    setObjectName(QStringLiteral("USB ") + device.id());
}

UsbRedirector::~UsbRedirector()
{
    stop();
    wait();
    libusb_unref_device(m_Handle);
}

void UsbRedirector::stop(const char* reason)
{
    // The first one to ask is the one whose reason is told
    const char* nobody = nullptr;
    m_StopReason.compare_exchange_strong(nobody, reason);
    m_Stop = true;
}

void UsbRedirector::finish(const char* reason)
{
    const char* asked = m_StopReason.load();
    m_Reason = asked != nullptr ? asked : reason;
}

void UsbRedirector::logCb(void*, int level, const char* message)
{
    if (level <= usbredirparser_error) {
        qWarning() << "USB:" << message;
    }
    else {
        qInfo() << "USB:" << message;
    }
}

// What QEMU says without the system inside the machine having a hand in it
static bool saidByQemuItself(quint32 type)
{
    return type == usb_redir_hello || type == usb_redir_filter_reject ||
            type == usb_redir_filter_filter || type == usb_redir_device_disconnect_ack;
}

void UsbGuestWatch::hear(const quint8* data, int size)
{
    int i = 0;
    while (i < size && !m_Asked) {
        if (!m_Body) {
            m_Header[m_Have++] = data[i++];
            if (m_Have < m_HeaderSize) {
                continue;
            }

            // The least significant byte goes first
            auto number = [this](int at) {
                return static_cast<quint32>(m_Header[at]) |
                        static_cast<quint32>(m_Header[at + 1]) << 8 |
                        static_cast<quint32>(m_Header[at + 2]) << 16 |
                        static_cast<quint32>(m_Header[at + 3]) << 24;
            };
            m_Type = number(0);
            m_Left = number(4);
            m_At = 0;
            m_Have = 0;

            // A length that cannot be is not what is expected here. Better to believe
            // a machine that works than to doubt it
            if (!saidByQemuItself(m_Type) || m_Left > USB_PACKET_MOST) {
                m_Asked = true;
                break;
            }
            m_Body = m_Left != 0;
            continue;
        }

        if (m_Type == usb_redir_hello) {
            // After the name of the program: what the machine can do
            if (m_At >= 64 && m_At < 68) {
                m_Caps |= static_cast<quint32>(data[i]) << (8 * (m_At - 64));
            }
            i++;
            m_At++;
            m_Left--;
        }
        else {
            quint32 taken = qMin(static_cast<quint32>(size - i), m_Left);
            i += static_cast<int>(taken);
            m_Left -= taken;
        }

        if (m_Left == 0) {
            m_Body = false;
            if (m_Type == usb_redir_hello) {
                // The packets carry longer numbers from here on when both sides can read
                // them, and this side can
                m_HeaderSize = (m_Caps & (1u << usb_redir_cap_64bits_ids)) != 0 ? 16 : 12;
            }
        }
    }
}

// Both ask for what is there and never wait: 0 is "nothing now", -1 is "never again"
int UsbRedirector::readCb(void* priv, uint8_t* data, int count)
{
    UsbRedirector* me = static_cast<UsbRedirector*>(priv);

    int got = static_cast<int>(recv(static_cast<UsbSocket>(me->m_Socket), reinterpret_cast<char*>(data), count, 0));
    if (got > 0) {
        me->m_PeerSpoke = true;
        if (!me->m_GuestAsked) {
            me->m_Watch.hear(data, got);
            if (me->m_Watch.asked()) {
                me->m_GuestAsked = true;
            }
        }
        return got;
    }
    if (got < 0 && socketBusy()) {
        return 0;
    }

    me->m_SocketFailed = true;
    return -1;
}

int UsbRedirector::writeCb(void* priv, uint8_t* data, int count)
{
    UsbRedirector* me = static_cast<UsbRedirector*>(priv);

    int sent = static_cast<int>(send(static_cast<UsbSocket>(me->m_Socket), reinterpret_cast<const char*>(data), count,
                                     MSG_NOSIGNAL));
    if (sent >= 0) {
        // What did not fit waits for the socket to take more
        me->m_Backlog = sent < count;
        return sent;
    }
    if (socketBusy()) {
        me->m_Backlog = true;
        return 0;
    }

    me->m_SocketFailed = true;
    return -1;
}

// The device has something to say, and it is said from the thread it was heard in. What
// does not fit into the socket now is sent by the thread of the redirector
void UsbRedirector::flushCb(void* priv)
{
    UsbRedirector* me = static_cast<UsbRedirector*>(priv);

    usbredirhost* host = me->m_Host;
    if (host != nullptr && !me->m_SocketFailed) {
        usbredirhost_write_guest_data(host);
    }
}

bool UsbRedirector::openDevice(libusb_device_handle** handle, UsbAccess& access)
{
    int err = libusb_open(m_Handle, handle);

    if (err == LIBUSB_ERROR_ACCESS) {
        switch (access.grant(m_Device.bus, m_Device.address, m_Stop)) {
        case UsbAccess::Granted:
            break;
        case UsbAccess::Canceled:
            finish("canceled");
            return false;
        case UsbAccess::Unavailable:
            qWarning().noquote() << "USB: this user may not open" << m_Device.label()
                                 << "and nothing that gives the access is installed";
            finish("access");
            return false;
        default:
            finish("access");
            return false;
        }

        for (int i = 0; i < USB_OPEN_ATTEMPTS && !m_Stop; i++) {
            err = libusb_open(m_Handle, handle);
            if (err != LIBUSB_ERROR_ACCESS) {
                break;
            }
            QThread::msleep(USB_OPEN_DELAY_MS);
        }
    }

    if (err != 0) {
        qWarning().noquote() << "USB:" << m_Device.label() << "cannot be opened:" << libusb_error_name(err);
#ifdef Q_OS_WIN
        // A device Windows has a driver of its own for is opened through UsbDk only
        if (err == LIBUSB_ERROR_NOT_SUPPORTED && !m_Capture) {
            finish("usbdk");
            return false;
        }
#endif
        finish(err == LIBUSB_ERROR_ACCESS ? "access" :
               err == LIBUSB_ERROR_NO_DEVICE ? "lost" : "open");
        return false;
    }
    return true;
}

bool UsbRedirector::connectSlot()
{
#ifdef Q_OS_WIN
    // May be asked for as many times as one likes
    static std::once_flag started;
    std::call_once(started, [] {
        WSADATA data;
        WSAStartup(MAKEWORD(2, 2), &data);
    });
#endif

    UsbSocket fd = socket(AF_INET, SOCK_STREAM, 0);
    if (!socketValid(fd)) {
        return false;
    }

    int on = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&on), sizeof(on));
#ifdef SO_NOSIGPIPE
    // Where a closed connection is told with a signal unless each socket asks not to
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, reinterpret_cast<const char*>(&on), sizeof(on));
#endif
    socketSetUp(fd);

    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(m_Port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    bool connected = ::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0;
    if (!connected && socketConnecting()) {
        QElapsedTimer timer;
        timer.start();
        while (!connected && !m_Stop && timer.elapsed() < USB_CONNECT_WAIT_MS) {
            if (socketWait(fd, false, true, 100)) {
                int err = 0;
                socklen_t size = sizeof(err);
                getsockopt(fd, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &size);
                if (err != 0) {
                    break;
                }
                connected = true;
            }
        }
    }

    if (!connected) {
        socketClose(fd);
        return false;
    }

    m_Socket = static_cast<qintptr>(fd);
    return true;
}

bool UsbRedirector::waitForPeer()
{
    QElapsedTimer timer;
    timer.start();

    while (!m_PeerSpoke) {
        if (m_Stop) {
            finish("detached");
            return false;
        }
        if (timer.elapsed() >= s_PeerWaitMs) {
            qWarning() << "USB: the virtual machine does not answer on a slot, port" << m_Port;
            finish("no_answer");
            return false;
        }

        socketWait(static_cast<UsbSocket>(m_Socket), true, false, 100);

        if (usbredirhost_read_guest_data(m_Host) != 0 || m_SocketFailed ||
                usbredirhost_write_guest_data(m_Host) < 0) {
            qWarning() << "USB: the connection to a slot was closed before the virtual machine answered, port" << m_Port;
            finish("slot");
            return false;
        }
    }
    return true;
}

bool UsbRedirector::readyToClaim(libusb_device_handle** handle, UsbAccess& access)
{
#ifdef Q_OS_WIN
    if (m_Capture) {
        // The system lets go of a drive first: opening the device pulls the drive out of
        // the system, and what was not written to it by then would be lost
        UsbWindows::Volumes volumes;
        if (m_Device.mayBeStorage()) {
            const char* error = volumes.take(m_Device.vendor, m_Device.product,
                                             m_Device.ports.isEmpty() ? 0 : m_Device.ports.last(), m_Stop);
            if (error) {
                qInfo().noquote() << "USB:" << m_Device.described() << "storage check:" << error;
                finish(error);
                return false;
            }
        }
        if (m_Stop) {
            finish("detached");
            return false;
        }
        // The volumes are let go when the drive is taken, or given back when it is not
        return openDevice(handle, access);
    }
#endif
#ifdef Q_OS_MACOS
    if (m_Device.mayBeStorage()) {
        const char* error = MacStorage::prepare(m_Handle, m_Stop);
        if (error) {
            qInfo() << "USB:" << m_Device.described() << "storage check:" << error;
            finish(error);
            return false;
        }
    }
#endif
    if (m_Stop) {
        finish("detached");
        return false;
    }
    if (m_Capture && *handle == nullptr) {
        return openDevice(handle, access);
    }
    return true;
}

void UsbRedirector::run()
{
    // Declared first, gone last: the access is taken back when the device is closed
    UsbAccess access;
    libusb_device_handle* handle = nullptr;

    if (m_Stop) {
        finish("detached");
    }
    else if (!m_Capture && !openDevice(&handle, access)) {
        // Told why already
    }
    else if (!connectSlot()) {
        qWarning() << "USB: no connection to a slot, port" << m_Port;
        finish("slot");
    }
    else {
        // Without the device: the system keeps it until the virtual machine is there to take it
        usbredirhost* host = usbredirhost_open_full(m_Context, nullptr, logCb, readCb, writeCb, flushCb,
                                                    allocLock, lockLock, unlockLock, freeLock,
                                                    this, "gorizontvs-protocol " VERSION_STR,
                                                    usbredirparser_info, 0);
        m_Host = host;
        if (host == nullptr) {
            finish("error");
        }
        else if (waitForPeer() && readyToClaim(&handle, access)) {
            // The device is the redirector's from here on, closed by it whatever happens
            int status = usbredirhost_set_device(host, handle);
            handle = nullptr;

            if (status != usb_redir_success) {
                qWarning().noquote() << "USB:" << m_Device.label() << "is not given away by the system, status" << status;
                m_ClaimStatus = status;
                finish("claim");
            }
            else {
                // QEMU takes the device at its word; whether the system inside the machine
                // sees it is known when that system asks for what the device is
                m_OfferedAt = nowMs();
                m_Phase = Offered;

                const char* reason = "detached";
                while (!m_Stop) {
                    if (m_GuestAsked && m_Phase == Offered) {
                        m_Phase = Attached;
                    }
                    socketWait(static_cast<UsbSocket>(m_Socket), true, m_Backlog, USB_POLL_MS);

                    // Also the way to learn that the device is not to be had any more
                    int result = usbredirhost_read_guest_data(m_Host);
                    if (result == usbredirhost_read_device_rejected) {
                        reason = "rejected";
                        break;
                    }
                    if (result == usbredirhost_read_device_lost) {
                        reason = "lost";
                        break;
                    }
                    if (result != 0 || usbredirhost_write_guest_data(m_Host) < 0 || m_SocketFailed) {
                        reason = m_SocketFailed ? "slot" : "error";
                        break;
                    }
                }
                finish(reason);
            }
        }
    }

    if (handle != nullptr) {
        libusb_close(handle);
    }
    usbredirhost* host = m_Host;
    if (host != nullptr) {
        // Stops what is being sent to the device and lets the system have it again
        usbredirhost_close(host);
        m_Host = nullptr;
    }
    if (m_Socket != -1) {
        socketClose(static_cast<UsbSocket>(m_Socket));
        m_Socket = -1;
    }
    access.release();

    m_Phase = Finished;
}

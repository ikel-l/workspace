#pragma once

#include "camframe.h"

#include <QString>
#include <QtGlobal>

#include <SDL.h>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

class CamSource;
class StatusText;

// The camera of this computer in the remote desktop.
//
// The GorizontVS client that started this program says, with the environment, whether the
// broker allows it: GORIZONTVS_CAM=1. Only then the host is asked to make a camera for the
// programs of the remote desktop, and only then the user can switch it on.
//
// Off when the stream starts. Ctrl+Alt+Shift+W switches it on and off, and so does the
// panel over the stream. Switched on, it waits: the camera of this computer is opened only
// while a program of the remote desktop takes the picture, the host says when. So the light
// of the camera is on only while somebody can see the picture.
//
// The pictures are compressed as it was agreed on with the host (VP8 made with libvpx, see
// CamEncoder), cut into pieces and sent with the control
// stream, see LiSendCameraData(). The host says how large and how frequent the picture may
// be and how many bits it may take, and asks for a key frame when it has lost something.
//
// Lives in the thread that takes the events of the stream window; the pictures are taken,
// compressed and sent in a thread of their own, which is there only while the camera is on.
class Camera
{
public:
    // What the host has asked for so far, see LiGetCameraRequest()
    struct Request
    {
        bool wanted = false;
        unsigned int keyFrames = 0;
        int width = 0;
        int height = 0;
        int fps = 0;
        int kbps = 0;
    };

    // How the picture gets to the host, whether the host takes it and what it asks for:
    // the tests have their own
    struct Link
    {
        std::function<bool()> available;
        // How the picture is compressed, LI_CAMERA_CODEC_*: what was agreed on with the host
        std::function<int()> codec;
        std::function<bool(Request*)> request;
        std::function<int(const char*, int)> send;
    };

    // Makes what the pictures are taken from; the camera deletes it. The tests have their own
    typedef std::function<CamSource*()> SourceFactory;

    // How long what happened to the camera is written over the stream
    static const Uint32 NoticeMs = 3000;

    Camera();
    Camera(const Link& link, const SourceFactory& factory);
    // With the host this program is connected to, and a camera of the tests
    explicit Camera(const SourceFactory& factory);
    ~Camera();

    // Whether this build can take pictures and compress them at all
    static bool isSupported();

    // How this program can compress the picture, for the stream configuration: the bits
    // LI_CAMERA_CODEC_BIT(). None in a build without a camera
    static unsigned int codecs();

    // What the broker allows, in a build that can
    static bool isAllowed();

    // What the host says, with what is out of the range put to its end and what it did not
    // say taken as 1280x720, 30 frames and 1200 kilobits in a second
    static CamLimits limitsOf(const Request& request);

    // Once the connection to the host is there. The texts go to the corner of the stream
    void start(StatusText* status);

    // The camera is closed. Before the connection is taken down
    void stop();

    // Allowed, and the host takes the picture
    bool isAvailable() const;

    // Switched on by the user. The picture is sent only while isSending()
    bool isOn() const
    {
        return m_On;
    }

    // The camera of this computer is open: a program of the remote desktop takes the picture
    bool isSending() const
    {
        return m_On && m_Sending.load();
    }

    // The last time the picture was to be sent, this computer gave no camera to take it
    // from, or took the camera away. Not so any more once it is switched on, or off by the user
    bool hasDeviceFailed() const
    {
        return m_DeviceFailed;
    }

    // What the shortcut does, and the switch of the panel over the stream. False: the
    // camera is not on after it
    bool toggle();

    // With every turn of the loop of the events: takes the text away when its time is over,
    // and says what the thread of the pictures has come to
    void tick();

    // The texts are in the language of the system; the tests say which
    void setRussian(bool russian)
    {
        m_Russian = russian;
    }

    // The frames and the pieces the host was given, and the pieces it could not be given
    quint64 framesSent() const
    {
        return m_Frames.load();
    }
    quint64 keyFramesSent() const
    {
        return m_KeyFrames.load();
    }
    quint64 piecesSent() const
    {
        return m_Pieces.load();
    }
    quint64 piecesFailed() const
    {
        return m_Failed.load();
    }
    // The pictures the encoder passed over to hold the bit rate
    quint64 picturesSkipped() const
    {
        return m_Skipped.load();
    }

private:
    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;

    void run();
    bool send(int codec, const std::vector<uint8_t>& frame, bool key, uint32_t timestampMs, int kbps, bool* whole);
    bool pause(int milliseconds);
    void join();
    void notice(int which);

    Link m_Link;
    SourceFactory m_Factory;
    StatusText* m_Status;
    bool m_Started;
    bool m_On;
    Uint32 m_NoticeUntil;
    QString m_NoticeText;
    bool m_NoticeShown;
    bool m_Russian;
    bool m_DeviceFailed;
    bool m_WasSending;

    std::thread m_Thread;
    std::mutex m_Lock;
    std::condition_variable m_Wake;
    bool m_Quit;
    // The thread has given up: no camera, or the camera is gone
    std::atomic<bool> m_Gone;
    std::atomic<bool> m_Sending;
    uint32_t m_FrameNumber;

    std::atomic<quint64> m_Frames;
    std::atomic<quint64> m_KeyFrames;
    std::atomic<quint64> m_Pieces;
    std::atomic<quint64> m_Failed;
    std::atomic<quint64> m_Skipped;
};

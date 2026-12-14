#pragma once

#include <QString>
#include <QtGlobal>

#include <SDL.h>

#include <atomic>
#include <functional>

class MicEncoder;
class StatusText;

// The microphone of this computer in the remote desktop.
//
// The GorizontVS client that started this program says, with the environment, whether the
// broker allows it: GORIZONTVS_MIC=1. Only then the host is asked to make a microphone for
// the programs of the remote desktop, and only then the user can switch it on.
//
// Off when the stream starts. Ctrl+Alt+Shift+A switches it on and off; the device is opened
// only while it is on, so that the system shows this program as listening only then. The
// sound is taken from the microphone the system has as the default one, made into Opus
// frames and sent with the control stream, see LiSendMicrophoneData().
//
// Lives in the thread that takes the events of the stream window; the sound is taken and
// sent in a thread of SDL.
class Microphone
{
public:
    // How the sound gets to the host and whether the host takes it: the tests have their own
    struct Link
    {
        std::function<bool()> available;
        std::function<int(const char*, int)> send;
    };

    // How long what happened to the microphone is written over the stream
    static const Uint32 NoticeMs = 3000;

    Microphone();
    explicit Microphone(const Link& link);
    ~Microphone();

    // What the broker allows
    static bool isAllowed();

    // Once the connection to the host is there. The texts go to the corner of the stream
    void start(StatusText* status);

    // The device is closed. Before the connection is taken down
    void stop();

    // Allowed, and the host takes the sound
    bool isAvailable() const;

    bool isOn() const
    {
        return m_Device != 0;
    }

    // The last time it was to be on, this computer gave no device to take the sound from,
    // or took the device away. Not so any more once it is switched on, or off by the user
    bool hasDeviceFailed() const
    {
        return m_DeviceFailed;
    }

    // What the shortcut does, and the switch of the panel over the stream. False: the
    // microphone is not on after it
    bool toggle();

    // With every turn of the loop of the events: takes the text away when its time is over
    void tick();

    // Every event of the loop: the microphone that was taken out of the computer is closed.
    // The event is not taken from the others
    void handleEvent(const SDL_Event* event);

    // The texts are in the language of the system; the tests say which
    void setRussian(bool russian)
    {
        m_Russian = russian;
    }

    // The packets the host was given, and those it could not be given
    quint64 packetsSent() const
    {
        return m_Sent.load();
    }

    quint64 packetsFailed() const
    {
        return m_Failed.load();
    }

private:
    Microphone(const Microphone&) = delete;
    Microphone& operator=(const Microphone&) = delete;

    static void captured(void* userdata, Uint8* stream, int length);

    bool open();
    void close();
    void notice(int which);

    Link m_Link;
    StatusText* m_Status;
    bool m_Started;
    bool m_AudioInitialized;
    SDL_AudioDeviceID m_Device;
    MicEncoder* m_Encoder;
    Uint32 m_NoticeUntil;
    QString m_NoticeText;
    bool m_NoticeShown;
    bool m_Russian;
    bool m_DeviceFailed;

    std::atomic<quint64> m_Sent;
    std::atomic<quint64> m_Failed;
};

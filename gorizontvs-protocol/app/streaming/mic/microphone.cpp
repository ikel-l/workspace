#include "microphone.h"

#include "micencoder.h"
#include "streaming/statustext.h"

#include <Limelight.h>

#include <QLocale>
#include <QStringList>
#include <QtGlobal>

namespace {

enum Text {
    TextOn,
    TextOff,
    TextNoDevice,
    TextNotTaken,
    TextCount
};

const char* const kTexts[2][TextCount] = {
    {
        "Microphone on",
        "Microphone off",
        "Microphone is not available",
        "The remote desktop does not take the microphone",
    },
    {
        "Микрофон включён",
        "Микрофон выключен",
        "Микрофон недоступен",
        "Удалённый рабочий стол не принимает микрофон",
    },
};

// The language the user reads the programs in, as the panel of the USB devices has it
bool systemIsRussian()
{
    QLocale locale = QLocale::system();
    QStringList wanted = locale.uiLanguages();
    QString first = wanted.isEmpty() ? locale.name() : wanted.first();
    return first.startsWith(QLatin1String("ru"), Qt::CaseInsensitive);
}

// Smaller than a frame, so that the frames leave evenly: a frame waits for the piece that
// fills it. SDL wants a power of two
const int CAPTURE_SAMPLES = 512;

Microphone::Link hostLink()
{
    Microphone::Link link;
    link.available = [] {
        return LiIsMicrophoneAvailable();
    };
    link.send = [](const char* packet, int length) {
        return LiSendMicrophoneData(packet, length);
    };
    return link;
}

}

Microphone::Microphone()
    : Microphone(hostLink())
{
}

Microphone::Microphone(const Link& link)
    : m_Link(link),
      m_Status(nullptr),
      m_Started(false),
      m_AudioInitialized(false),
      m_Device(0),
      m_Encoder(nullptr),
      m_NoticeUntil(0),
      m_NoticeShown(false),
      m_Russian(systemIsRussian()),
      m_DeviceFailed(false),
      m_Sent(0),
      m_Failed(0)
{
}

Microphone::~Microphone()
{
    stop();
}

bool Microphone::isAllowed()
{
    return qgetenv("GORIZONTVS_MIC") == "1";
}

void Microphone::start(StatusText* status)
{
    if (m_Started) {
        return;
    }

    m_Status = status;
    m_Started = true;

    if (!isAllowed()) {
        return;
    }

    if (isAvailable()) {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Microphone: allowed, the remote desktop takes the sound; off until Ctrl+Alt+Shift+A");
    }
    else {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Microphone: allowed, but the remote desktop does not take the sound (its stream server is older or has the microphone switched off)");
    }
}

void Microphone::stop()
{
    if (!m_Started) {
        return;
    }

    close();

    if (m_NoticeShown && m_Status != nullptr) {
        m_Status->setNotice(QString());
    }
    m_NoticeShown = false;

    delete m_Encoder;
    m_Encoder = nullptr;
    m_Status = nullptr;
    m_Started = false;
}

bool Microphone::isAvailable() const
{
    return m_Started && isAllowed() && m_Link.available && m_Link.available();
}

bool Microphone::toggle()
{
    if (!m_Started || !isAllowed()) {
        // The broker did not allow it: the shortcut is not for this program
        return false;
    }

    if (isOn()) {
        close();
        m_DeviceFailed = false;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Microphone: off, %llu packet(s) sent, %llu not sent",
                    (unsigned long long)m_Sent.load(), (unsigned long long)m_Failed.load());
        notice(TextOff);
        return false;
    }

    if (!isAvailable()) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Microphone: not switched on, the remote desktop does not take the sound");
        notice(TextNotTaken);
        return false;
    }

    if (!open()) {
        m_DeviceFailed = true;
        notice(TextNoDevice);
        return false;
    }

    m_DeviceFailed = false;
    notice(TextOn);
    return true;
}

void Microphone::tick()
{
    if (m_NoticeShown && SDL_TICKS_PASSED(SDL_GetTicks(), m_NoticeUntil)) {
        m_NoticeShown = false;
        // Not when the camera has said something after it: that text has its own time
        if (m_Status != nullptr && m_Status->shown() == m_NoticeText) {
            m_Status->setNotice(QString());
        }
    }
}

void Microphone::handleEvent(const SDL_Event* event)
{
    if (event->type != SDL_AUDIODEVICEREMOVED || !event->adevice.iscapture ||
            m_Device == 0 || event->adevice.which != m_Device) {
        return;
    }

    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "Microphone: the device is gone, off; %llu packet(s) sent, %llu not sent",
                (unsigned long long)m_Sent.load(), (unsigned long long)m_Failed.load());
    close();
    m_DeviceFailed = true;
    notice(TextNoDevice);
}

void Microphone::notice(int which)
{
    if (m_Status == nullptr) {
        return;
    }

    m_NoticeText = QString::fromUtf8(kTexts[m_Russian ? 1 : 0][which]);
    m_Status->setNotice(m_NoticeText);
    m_NoticeUntil = SDL_GetTicks() + NoticeMs;
    m_NoticeShown = true;
}

bool Microphone::open()
{
    if (m_Encoder == nullptr) {
        m_Encoder = new MicEncoder();
    }
    if (!m_Encoder->isReady()) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Microphone: the Opus encoder could not be made");
        return false;
    }

    // What plays the sound of the stream holds the subsystem too; SDL counts who does
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Microphone: SDL_InitSubSystem(SDL_INIT_AUDIO) failed: %s",
                     SDL_GetError());
        return false;
    }
    m_AudioInitialized = true;

    // The frames before the pause are of no use to what comes now
    m_Encoder->restart();

    SDL_AudioSpec want, have;
    SDL_zero(want);
    SDL_zero(have);
    want.freq = MicEncoder::SampleRate;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = CAPTURE_SAMPLES;
    want.callback = captured;
    want.userdata = this;

    // The default microphone of the system. Nothing may differ from what was asked for:
    // SDL converts what the device gives
    m_Device = SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0);
    if (m_Device == 0) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Microphone: no device to take the sound from: %s",
                     SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        m_AudioInitialized = false;
        return false;
    }

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Microphone: on, %d Hz, %d channel(s), pieces of %d samples, driver %s; Opus %d bit/s, frames of %d ms",
                have.freq, have.channels, have.samples,
                SDL_GetCurrentAudioDriver() != nullptr ? SDL_GetCurrentAudioDriver() : "unknown",
                MicEncoder::Bitrate, 1000 * MicEncoder::FrameSamples / MicEncoder::SampleRate);

    SDL_PauseAudioDevice(m_Device, 0);
    return true;
}

void Microphone::close()
{
    if (m_Device != 0) {
        // Returns when the thread that takes the sound is not in captured() any more
        SDL_CloseAudioDevice(m_Device);
        m_Device = 0;
    }

    if (m_AudioInitialized) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        m_AudioInitialized = false;
    }
}

// In a thread of SDL
void Microphone::captured(void* userdata, Uint8* stream, int length)
{
    Microphone* self = (Microphone*)userdata;

    self->m_Encoder->feed((const int16_t*)stream, length / (int)sizeof(int16_t), [self](const char* packet, int packetLength) {
        if (self->m_Link.send && self->m_Link.send(packet, packetLength) == 0) {
            self->m_Sent++;
        }
        else {
            self->m_Failed++;
        }
    });
}

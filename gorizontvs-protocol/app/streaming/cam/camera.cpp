#include "camera.h"

#include "streaming/statustext.h"

#include <Limelight.h>

#include <QLocale>
#include <QStringList>
#include <QtGlobal>

#include <algorithm>
#include <memory>
#include <vector>

#ifdef HAVE_CAMERA
#include "camencoder.h"
#include "campacket.h"
#include "camsource.h"
#if defined(Q_OS_LINUX)
#include "camv4l2.h"
#elif defined(Q_OS_WIN32)
#include "camwinmf.h"
#elif defined(Q_OS_DARWIN)
#include "camavf.h"
#endif
#endif

namespace {

enum Text {
    TextOn,
    TextOff,
    TextNoDevice,
    TextNotTaken,
    TextSending,
    TextNotSending,
    TextCount
};

const char* const kTexts[2][TextCount] = {
    {
        "Camera on: waiting for a program of the remote desktop",
        "Camera off",
        "Camera is not available",
        "The remote desktop does not take the camera",
        "Camera: the picture is being sent",
        "Camera: the picture is not sent any more",
    },
    {
        "Камера включена: ждёт программу удалённого рабочего стола",
        "Камера выключена",
        "Камера недоступна",
        "Удалённый рабочий стол не принимает камеру",
        "Камера: изображение передаётся",
        "Камера: изображение больше не передаётся",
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

Camera::Link hostLink()
{
    Camera::Link link;
    link.available = [] {
        return LiIsCameraAvailable();
    };
    link.codec = [] {
        return LiGetCameraCodec();
    };
    link.request = [](Camera::Request* request) {
        LI_CAMERA_REQUEST asked;
        if (!LiGetCameraRequest(&asked)) {
            return false;
        }
        request->wanted = asked.wanted;
        request->keyFrames = asked.keyFrames;
        request->width = asked.width;
        request->height = asked.height;
        request->fps = asked.fps;
        request->kbps = asked.kbps;
        return true;
    };
    link.send = [](const char* packet, int length) {
        return LiSendCameraData(packet, length);
    };
    return link;
}

Camera::SourceFactory systemCamera()
{
#if defined(HAVE_CAMERA) && defined(Q_OS_LINUX)
    return []() -> CamSource* {
        return new CamV4l2();
    };
#elif defined(HAVE_CAMERA) && defined(Q_OS_WIN32)
    return []() -> CamSource* {
        return new CamWinMf();
    };
#elif defined(HAVE_CAMERA) && defined(Q_OS_DARWIN)
    return []() -> CamSource* {
        return new CamAvf();
    };
#else
    return Camera::SourceFactory();
#endif
}

#ifdef HAVE_CAMERA
// How often the host is asked what it wants while nothing is sent
const int kIdleMs = 50;
// How long a picture is waited for before the host is asked again
const int kReadMs = 100;
// A camera that is open and gives nothing for so long is of no use
const Uint32 kSilentMs = 5000;
// So many frames in a row that could not be made: the encoder is of no use
const int kMostBadFrames = 30;
// A frame leaves at twice the bit rate at most, so that a key frame is not a burst that
// holds up the keys and the pointer on a thin link; but not for longer than this
const int kLongestSendMs = 250;
#endif

}

Camera::Camera()
    : Camera(hostLink(), systemCamera())
{
}

Camera::Camera(const SourceFactory& factory)
    : Camera(hostLink(), factory)
{
}

Camera::Camera(const Link& link, const SourceFactory& factory)
    : m_Link(link),
      m_Factory(factory),
      m_Status(nullptr),
      m_Started(false),
      m_On(false),
      m_NoticeUntil(0),
      m_NoticeShown(false),
      m_Russian(systemIsRussian()),
      m_DeviceFailed(false),
      m_WasSending(false),
      m_Quit(false),
      m_Gone(false),
      m_Sending(false),
      m_FrameNumber(0),
      m_Frames(0),
      m_KeyFrames(0),
      m_Pieces(0),
      m_Failed(0),
      m_Skipped(0)
{
}

Camera::~Camera()
{
    stop();
}

bool Camera::isSupported()
{
#ifdef HAVE_CAMERA
    return true;
#else
    return false;
#endif
}

unsigned int Camera::codecs()
{
#ifdef HAVE_CAMERA
    return CamEncoder::codecs();
#else
    return 0;
#endif
}

bool Camera::isAllowed()
{
    return isSupported() && qgetenv("GORIZONTVS_CAM") == "1";
}

CamLimits Camera::limitsOf(const Request& request)
{
    CamLimits defaults;
    CamLimits limits;
    limits.width = qBound(160, request.width > 0 ? request.width : defaults.width, 1920);
    limits.height = qBound(120, request.height > 0 ? request.height : defaults.height, 1080);
    limits.fps = qBound(1, request.fps > 0 ? request.fps : defaults.fps, 60);
    limits.kbps = qBound(100, request.kbps > 0 ? request.kbps : defaults.kbps, 8000);
    return limits;
}

void Camera::start(StatusText* status)
{
    if (m_Started) {
        return;
    }

    m_Status = status;
    m_Started = true;

    if (!isAllowed()) {
        if (!isSupported() && qgetenv("GORIZONTVS_CAM") == "1") {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Camera: allowed, but this build of the program cannot send the picture of a camera");
        }
        return;
    }

    if (isAvailable()) {
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Camera: allowed, the remote desktop takes the picture; off until Ctrl+Alt+Shift+W");
    }
    else {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Camera: allowed, but the remote desktop does not take the picture (its stream server is older or has the camera switched off)");
    }
}

void Camera::stop()
{
    if (!m_Started) {
        return;
    }

    if (m_On) {
        join();
        m_On = false;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Camera: off with the stream, %llu frame(s) sent in %llu piece(s), %llu piece(s) not sent",
                    (unsigned long long)m_Frames.load(), (unsigned long long)m_Pieces.load(),
                    (unsigned long long)m_Failed.load());
    }

    if (m_NoticeShown && m_Status != nullptr && m_Status->shown() == m_NoticeText) {
        m_Status->setNotice(QString());
    }
    m_NoticeShown = false;
    m_Status = nullptr;
    m_Started = false;
    m_WasSending = false;
}

bool Camera::isAvailable() const
{
    if (!m_Started || !isAllowed() || !m_Factory || !m_Link.available || !m_Link.available()) {
        return false;
    }
    // Compressed as it was agreed on with the host: only when this program can
    int codec = m_Link.codec ? m_Link.codec() : 0;
    return codec >= 1 && codec <= 32 && (codecs() & LI_CAMERA_CODEC_BIT(codec)) != 0;
}

bool Camera::toggle()
{
    if (!m_Started || !isAllowed()) {
        // The broker did not allow it: the shortcut is not for this program
        return false;
    }

    if (m_On) {
        join();
        m_On = false;
        m_DeviceFailed = false;
        m_WasSending = false;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Camera: off, %llu frame(s) sent in %llu piece(s), %llu piece(s) not sent",
                    (unsigned long long)m_Frames.load(), (unsigned long long)m_Pieces.load(),
                    (unsigned long long)m_Failed.load());
        notice(TextOff);
        return false;
    }

    if (!isAvailable()) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "Camera: not switched on, the remote desktop does not take the picture");
        notice(TextNotTaken);
        return false;
    }

    m_DeviceFailed = false;
    m_WasSending = false;
    m_Gone = false;
    m_Sending = false;
    m_Quit = false;
    m_On = true;
    m_Thread = std::thread([this] {
        run();
    });

    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "Camera: on; the camera of this computer is opened when a program of the remote desktop takes the picture");
    notice(TextOn);
    return true;
}

void Camera::tick()
{
    if (m_On) {
        if (m_Gone) {
            // No camera to take the picture from, or it was taken away
            join();
            m_On = false;
            m_DeviceFailed = true;
            m_WasSending = false;
            notice(TextNoDevice);
        }
        else {
            // The user is told when somebody starts to look, and when nobody does any more
            bool sending = m_Sending.load();
            if (sending != m_WasSending) {
                m_WasSending = sending;
                notice(sending ? TextSending : TextNotSending);
            }
        }
    }

    if (m_NoticeShown && SDL_TICKS_PASSED(SDL_GetTicks(), m_NoticeUntil)) {
        m_NoticeShown = false;
        // Not when the microphone has said something after it: that text has its own time
        if (m_Status != nullptr && m_Status->shown() == m_NoticeText) {
            m_Status->setNotice(QString());
        }
    }
}

void Camera::notice(int which)
{
    if (m_Status == nullptr) {
        return;
    }

    m_NoticeText = QString::fromUtf8(kTexts[m_Russian ? 1 : 0][which]);
    m_Status->setNotice(m_NoticeText);
    m_NoticeUntil = SDL_GetTicks() + NoticeMs;
    m_NoticeShown = true;
}

void Camera::join()
{
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_Quit = true;
    }
    m_Wake.notify_all();
    if (m_Thread.joinable()) {
        // Returns when the camera of this computer is closed
        m_Thread.join();
    }
    m_Sending = false;
}

// In the thread of the pictures. False: the camera is being switched off
bool Camera::pause(int milliseconds)
{
    std::unique_lock<std::mutex> lock(m_Lock);
    if (milliseconds > 0) {
        m_Wake.wait_for(lock, std::chrono::milliseconds(milliseconds), [this] {
            return m_Quit;
        });
    }
    return !m_Quit;
}

#ifdef HAVE_CAMERA

// In the thread of the pictures
void Camera::run()
{
    std::unique_ptr<CamSource> source(m_Factory ? m_Factory() : nullptr);
    std::unique_ptr<CamEncoder> made;
    CamFrame picture;
    CamFrame newer;
    std::vector<uint8_t> frame;

    bool open = false;
    CamLimits limits;
    int sourceFps = 0;
    int encoderFps = 0;
    unsigned int keySeen = 0;
    bool paced = false;
    Uint32 due = 0;
    Uint32 lastPicture = 0;
    int badFrames = 0;
    // Frames in a row that were too long to be sent
    int longFrames = 0;

    auto closeCamera = [&](const char* why) {
        if (!open) {
            return;
        }
        source->close();
        if (made) {
            made->stop();
        }
        open = false;
        m_Sending = false;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "Camera: the camera of this computer is closed, %s; %llu frame(s) sent so far",
                    why, (unsigned long long)m_Frames.load());
    };

    while (pause(0)) {
        Request request;
        bool wanted = m_Link.request && m_Link.request(&request) && request.wanted;
        CamLimits now = limitsOf(request);

        if (open && !wanted) {
            closeCamera("no program of the remote desktop takes the picture");
        }
        else if (open && now != limits) {
            closeCamera("the remote desktop asks for another picture");
        }

        if (!wanted) {
            if (!pause(kIdleMs)) {
                break;
            }
            continue;
        }

        if (!open) {
            if (!made) {
                // Compressed as it was agreed on with the host when the connection was made
                int codec = m_Link.codec ? m_Link.codec() : 0;
                made = CamEncoder::make(codec);
                if (!made) {
                    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                                 "Camera: this program has no encoder for the codec %d", codec);
                    m_Gone = true;
                    break;
                }
            }

            std::string error = "this build has no camera";
            limits = now;
            if (source == nullptr || !source->open(limits, &sourceFps, &error)) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Camera: no camera to take the picture from: %s", error.c_str());
                m_Gone = true;
                break;
            }

            open = true;
            sourceFps = qBound(1, sourceFps, 240);
            encoderFps = 0;
            keySeen = request.keyFrames;
            paced = false;
            lastPicture = SDL_GetTicks();
            badFrames = 0;
            longFrames = 0;
            m_Sending = true;
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                        "Camera: a program of the remote desktop takes the picture: %s; at most %dx%d, %d frames and %d kbit in a second; %s",
                        source->description().c_str(), limits.width, limits.height, limits.fps, limits.kbps,
                        made->name());
        }

        int got = source->read(&picture, kReadMs);
        if (got == 0 && SDL_GetTicks() - lastPicture > kSilentMs) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Camera: the camera gives no pictures");
            got = -1;
        }
        if (got < 0) {
            closeCamera("the camera is gone");
            m_Gone = true;
            break;
        }
        if (got == 0) {
            continue;
        }

        // The latest of what the camera has taken while the frame before was on its way
        while (source->read(&newer, 0) == 1) {
            std::swap(picture, newer);
        }
        lastPicture = SDL_GetTicks();

        // Not more often than the host wants
        if (sourceFps > limits.fps) {
            Uint32 interval = 1000 / (Uint32)limits.fps;
            if (paced && (Sint32)(picture.timestampMs - due) < 0) {
                continue;
            }
            // A picture that came late does not let two come at once after it
            due = paced && (Sint32)(picture.timestampMs - due) < (Sint32)interval ? due + interval
                                                                                  : picture.timestampMs + interval;
            paced = true;
        }

        if (picture.width > limits.width || picture.height > limits.height || picture.width < 16 ||
                picture.height < 16) {
            // Never more than the host has asked for
            if (++badFrames > kMostBadFrames) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Camera: the pictures are %dx%d, the remote desktop takes %dx%d at most",
                             picture.width, picture.height, limits.width, limits.height);
                closeCamera("its pictures cannot be sent");
                m_Gone = true;
                break;
            }
            continue;
        }

        if (!made->isStarted() || picture.width != made->width() || picture.height != made->height()) {
            encoderFps = std::min(sourceFps, limits.fps);
            if (!made->start(picture.width, picture.height, encoderFps, limits.kbps)) {
                closeCamera("there is no encoder for its pictures");
                m_Gone = true;
                break;
            }
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                        "Camera: compressed frames of %dx%d, %d frames and %d kbit in a second",
                        picture.width, picture.height, encoderFps, limits.kbps);
        }

        if (request.keyFrames != keySeen) {
            keySeen = request.keyFrames;
            made->requestKeyFrame();
        }

        bool key = false;
        if (!made->encode(picture, &frame, &key)) {
            if (++badFrames > kMostBadFrames) {
                closeCamera("the encoder does not make frames of its pictures");
                m_Gone = true;
                break;
            }
            continue;
        }
        badFrames = 0;

        if (frame.empty()) {
            m_Skipped++;
            continue;
        }
        if (CamPacket::pieceCount(frame.size()) == 0) {
            // The frames after it need it, so a key frame comes next
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                        "Camera: a frame of %d bytes is too long to be sent", (int)frame.size());
            made->requestKeyFrame();
            // Not for ever: pictures no frame of which can be sent are not a camera
            if (++longFrames > kMostBadFrames) {
                closeCamera("its pictures cannot be sent");
                m_Gone = true;
                break;
            }
            continue;
        }
        longFrames = 0;

        bool whole = true;
        if (!send(made->codec(), frame, key, picture.timestampMs, limits.kbps, &whole)) {
            break;
        }
        if (!whole) {
            // The host cannot use the frames after a frame it did not get
            made->requestKeyFrame();
        }
    }

    if (open) {
        closeCamera("switched off");
    }
    m_Sending = false;
}

// False: the camera is being switched off
bool Camera::send(int codec, const std::vector<uint8_t>& frame, bool key, uint32_t timestampMs, int kbps, bool* whole)
{
    // Bytes in a millisecond
    double rate = std::max(2.0 * kbps / 8.0, (double)frame.size() / kLongestSendMs);
    Uint32 started = SDL_GetTicks();
    size_t sent = 0;
    bool quit = false;
    *whole = true;

    CamPacket::cut(codec, m_FrameNumber, timestampMs, key, frame.data(), frame.size(),
                   [&](const char* packet, int length) {
        // Not before its time
        int ahead = (int)(sent / rate) - (int)(SDL_GetTicks() - started);
        if (ahead >= 2 && !pause(ahead)) {
            quit = true;
            return false;
        }

        if (m_Link.send && m_Link.send(packet, length) == 0) {
            m_Pieces++;
        }
        else {
            // The rest of the frame is of no use to the host without this piece
            m_Failed++;
            *whole = false;
            return false;
        }
        sent += (size_t)length;
        return true;
    });

    // A number is used once, whatever became of the frame
    m_FrameNumber++;
    if (*whole && !quit) {
        m_Frames++;
        if (key) {
            m_KeyFrames++;
        }
    }
    return !quit;
}

#else

void Camera::run()
{
    m_Gone = true;
}

bool Camera::send(int, const std::vector<uint8_t>&, bool, uint32_t, int, bool*)
{
    return false;
}

#endif

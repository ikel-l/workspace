#include "camv4l2.h"

#include "camconvert.h"

#include <SDL.h>

#include <linux/videodev2.h>

#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace {

const int kDevices = 64;
const unsigned int kBuffers = 4;
// So many pictures in a second are enough to prefer a larger picture to a more frequent one
const int kGoodFps = 15;

std::string fourcc(unsigned int format)
{
    char text[5] = {(char)(format & 0xff), (char)((format >> 8) & 0xff), (char)((format >> 16) & 0xff),
                    (char)((format >> 24) & 0xff), 0};
    return text;
}

bool readable(unsigned int format)
{
    return format == V4L2_PIX_FMT_YUYV || (format == V4L2_PIX_FMT_MJPEG && CamJpeg::isSupported());
}

int fpsOf(const v4l2_fract& interval)
{
    if (interval.numerator == 0 || interval.denominator == 0) {
        return 0;
    }
    return (int)((interval.denominator + interval.numerator / 2) / interval.numerator);
}

}

V4l2Api V4l2Api::system()
{
    V4l2Api api;
    api.open = [](const char* path) {
        return ::open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    };
    api.close = [](int fd) {
        ::close(fd);
    };
    api.control = [](int fd, unsigned long request, void* argument) {
        int result;
        do {
            result = ::ioctl(fd, request, argument);
        } while (result == -1 && errno == EINTR);
        return result;
    };
    api.map = [](int fd, size_t length, off_t offset) -> void* {
        void* at = ::mmap(nullptr, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, offset);
        return at == MAP_FAILED ? nullptr : at;
    };
    api.unmap = [](void* at, size_t length) {
        ::munmap(at, length);
    };
    api.wait = [](int fd, int timeoutMs) {
        pollfd waiting;
        waiting.fd = fd;
        waiting.events = POLLIN;
        waiting.revents = 0;
        int result;
        do {
            result = ::poll(&waiting, 1, timeoutMs);
        } while (result == -1 && errno == EINTR);
        if (result < 0 || (result > 0 && (waiting.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)) {
            return -1;
        }
        return result;
    };
    return api;
}

CamV4l2::CamV4l2()
    : CamV4l2(V4l2Api::system())
{
}

CamV4l2::CamV4l2(const V4l2Api& api)
    : m_Api(api),
      m_Fd(-1),
      m_Stride(0),
      m_Streaming(false),
      m_Jpeg(nullptr),
      m_Unreadable(0)
{
}

CamV4l2::~CamV4l2()
{
    close();
}

std::string CamV4l2::description() const
{
    if (m_Fd < 0) {
        return "no camera";
    }
    return m_Path + " (" + m_Name + "), " + std::to_string(m_Mode.width) + "x" + std::to_string(m_Mode.height) +
            " " + fourcc(m_Mode.format) + ", " + std::to_string(m_Mode.fps) + " frames in a second";
}

bool CamV4l2::open(const CamLimits& limits, int* fps, std::string* error)
{
    close();

    std::string reason = "no camera is connected";
    bool opened = false;

    const char* named = getenv("GORIZONTVS_CAM_DEVICE");
    if (named != nullptr && named[0] != 0) {
        opened = openDevice(named, limits, &reason);
    }
    else {
        for (int i = 0; i < kDevices && !opened; i++) {
            std::string why;
            opened = openDevice("/dev/video" + std::to_string(i), limits, &why);
            // What is wrong with a camera that is there says more than that others are not
            if (!opened && !why.empty()) {
                reason = why;
            }
        }
    }

    if (!opened) {
        if (error != nullptr) {
            *error = reason;
        }
        return false;
    }

    m_Limits = limits;
    m_Unreadable = 0;
    if (fps != nullptr) {
        *fps = m_Mode.fps;
    }
    return true;
}

// The text stays empty for what is not a camera at all
bool CamV4l2::openDevice(const std::string& path, const CamLimits& limits, std::string* error)
{
    int fd = m_Api.open(path.c_str());
    if (fd < 0) {
        if (errno != ENOENT && errno != ENODEV && errno != ENXIO) {
            *error = path + ": " + strerror(errno);
        }
        return false;
    }
    m_Fd = fd;
    m_Path = path;

    v4l2_capability capability;
    memset(&capability, 0, sizeof(capability));
    if (m_Api.control(fd, VIDIOC_QUERYCAP, &capability) != 0) {
        release();
        return false;
    }
    unsigned int can = (capability.capabilities & V4L2_CAP_DEVICE_CAPS) != 0 ? capability.device_caps
                                                                           : capability.capabilities;
    if ((can & V4L2_CAP_VIDEO_CAPTURE) == 0 || (can & V4L2_CAP_STREAMING) == 0) {
        // The second device of a camera, the one with the notes about the pictures, is such
        release();
        return false;
    }
    capability.card[sizeof(capability.card) - 1] = 0;
    m_Name = (const char*)capability.card;

    std::vector<Mode> all = modes(fd, limits);
    if (all.empty()) {
        *error = path + " (" + m_Name + "): gives no pictures this program can read (YUYV" +
                (CamJpeg::isSupported() ? " or Motion JPEG" : "") + ")";
        release();
        return false;
    }
    std::sort(all.begin(), all.end(), [&limits](const Mode& one, const Mode& other) {
        return better(one, other, limits);
    });

    // The best the camera agrees to
    std::string why = "the camera takes none of its formats";
    for (const Mode& wanted : all) {
        v4l2_format format;
        memset(&format, 0, sizeof(format));
        format.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        format.fmt.pix.width = (unsigned int)wanted.width;
        format.fmt.pix.height = (unsigned int)wanted.height;
        format.fmt.pix.pixelformat = wanted.format;
        format.fmt.pix.field = V4L2_FIELD_NONE;
        if (m_Api.control(fd, VIDIOC_S_FMT, &format) != 0) {
            why = std::string("VIDIOC_S_FMT: ") + strerror(errno);
            if (errno == EBUSY) {
                // Another program has the camera
                break;
            }
            continue;
        }
        if (!readable(format.fmt.pix.pixelformat) || format.fmt.pix.width < 16 || format.fmt.pix.height < 16 ||
                format.fmt.pix.width > 8192 || format.fmt.pix.height > 8192) {
            why = "the camera changed the format to " + fourcc(format.fmt.pix.pixelformat);
            continue;
        }

        m_Mode.format = format.fmt.pix.pixelformat;
        m_Mode.width = (int)format.fmt.pix.width;
        m_Mode.height = (int)format.fmt.pix.height;
        m_Mode.fps = wanted.fps;
        m_Stride = (int)format.fmt.pix.bytesperline;
        if (m_Stride < m_Mode.width * 2) {
            m_Stride = m_Mode.width * 2;
        }

        // As often as the limits allow; a camera that cannot be told gives what it gives
        v4l2_streamparm parameters;
        memset(&parameters, 0, sizeof(parameters));
        parameters.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        parameters.parm.capture.timeperframe.numerator = 1;
        parameters.parm.capture.timeperframe.denominator = (unsigned int)std::max(1, std::min(wanted.fps, limits.fps));
        if (m_Api.control(fd, VIDIOC_S_PARM, &parameters) == 0 && fpsOf(parameters.parm.capture.timeperframe) > 0) {
            m_Mode.fps = fpsOf(parameters.parm.capture.timeperframe);
        }

        if (startStream(&why)) {
            return true;
        }
        break;
    }

    *error = path + " (" + m_Name + "): " + why;
    release();
    return false;
}

int CamV4l2::bestFps(int fd, unsigned int format, int width, int height)
{
    int best = 0;
    for (unsigned int index = 0; index < 64; index++) {
        v4l2_frmivalenum interval;
        memset(&interval, 0, sizeof(interval));
        interval.index = index;
        interval.pixel_format = format;
        interval.width = (unsigned int)width;
        interval.height = (unsigned int)height;
        if (m_Api.control(fd, VIDIOC_ENUM_FRAMEINTERVALS, &interval) != 0) {
            break;
        }
        if (interval.type == V4L2_FRMIVAL_TYPE_DISCRETE) {
            best = std::max(best, fpsOf(interval.discrete));
        }
        else {
            // The shortest time between two pictures
            best = std::max(best, fpsOf(interval.stepwise.min));
            break;
        }
    }
    // A camera that does not say is taken for an ordinary one
    return best > 0 ? best : 30;
}

std::vector<CamV4l2::Mode> CamV4l2::modes(int fd, const CamLimits& limits)
{
    std::vector<Mode> all;

    for (unsigned int index = 0; index < 64; index++) {
        v4l2_fmtdesc description;
        memset(&description, 0, sizeof(description));
        description.index = index;
        description.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (m_Api.control(fd, VIDIOC_ENUM_FMT, &description) != 0) {
            break;
        }
        if (!readable(description.pixelformat)) {
            continue;
        }

        bool sized = false;
        for (unsigned int sizeIndex = 0; sizeIndex < 256; sizeIndex++) {
            v4l2_frmsizeenum size;
            memset(&size, 0, sizeof(size));
            size.index = sizeIndex;
            size.pixel_format = description.pixelformat;
            if (m_Api.control(fd, VIDIOC_ENUM_FRAMESIZES, &size) != 0) {
                break;
            }

            Mode mode;
            mode.format = description.pixelformat;
            if (size.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                mode.width = (int)size.discrete.width;
                mode.height = (int)size.discrete.height;
            }
            else {
                // Any size between two: the one of the limits, or the nearest to it
                unsigned int stepWidth = std::max(1u, size.stepwise.step_width);
                unsigned int stepHeight = std::max(1u, size.stepwise.step_height);
                unsigned int width = std::min(std::max((unsigned int)limits.width, size.stepwise.min_width),
                                              size.stepwise.max_width);
                unsigned int height = std::min(std::max((unsigned int)limits.height, size.stepwise.min_height),
                                               size.stepwise.max_height);
                mode.width = (int)(size.stepwise.min_width + (width - size.stepwise.min_width) / stepWidth * stepWidth);
                mode.height = (int)(size.stepwise.min_height + (height - size.stepwise.min_height) / stepHeight * stepHeight);
            }
            if (mode.width >= 16 && mode.height >= 16) {
                mode.fps = bestFps(fd, mode.format, mode.width, mode.height);
                all.push_back(mode);
                sized = true;
            }
            if (size.type != V4L2_FRMSIZE_TYPE_DISCRETE) {
                break;
            }
        }

        if (!sized) {
            // A camera that does not list its sizes is asked for the one of the limits
            Mode mode;
            mode.format = description.pixelformat;
            mode.width = limits.width;
            mode.height = limits.height;
            mode.fps = 30;
            all.push_back(mode);
        }
    }

    return all;
}

// Whether the one is to be tried before the other
bool CamV4l2::better(const Mode& one, const Mode& other, const CamLimits& limits)
{
    auto rank = [&limits](const Mode& mode, long long values[5]) {
        bool fits = mode.width <= limits.width && mode.height <= limits.height;
        int fps = std::min(mode.fps, limits.fps);
        long long area = (long long)mode.width * mode.height;
        values[0] = fits ? 1 : 0;
        values[1] = fps >= std::min(kGoodFps, limits.fps) ? 1 : 0;
        // Within the limits the largest, outside of them the smallest
        values[2] = fits ? area : -area;
        values[3] = fps;
        // Nothing is lost in a picture that was not compressed
        values[4] = mode.format == V4L2_PIX_FMT_YUYV ? 1 : 0;
    };

    long long left[5];
    long long right[5];
    rank(one, left);
    rank(other, right);
    for (int i = 0; i < 5; i++) {
        if (left[i] != right[i]) {
            return left[i] > right[i];
        }
    }
    return false;
}

bool CamV4l2::startStream(std::string* error)
{
    v4l2_requestbuffers request;
    memset(&request, 0, sizeof(request));
    request.count = kBuffers;
    request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    request.memory = V4L2_MEMORY_MMAP;
    if (m_Api.control(m_Fd, VIDIOC_REQBUFS, &request) != 0 || request.count < 2) {
        *error = std::string("VIDIOC_REQBUFS: ") + strerror(errno);
        return false;
    }

    for (unsigned int index = 0; index < request.count; index++) {
        v4l2_buffer buffer;
        memset(&buffer, 0, sizeof(buffer));
        buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buffer.memory = V4L2_MEMORY_MMAP;
        buffer.index = index;
        if (m_Api.control(m_Fd, VIDIOC_QUERYBUF, &buffer) != 0) {
            *error = std::string("VIDIOC_QUERYBUF: ") + strerror(errno);
            return false;
        }

        Buffer mapped;
        mapped.length = buffer.length;
        mapped.at = m_Api.map(m_Fd, buffer.length, (off_t)buffer.m.offset);
        if (mapped.at == nullptr) {
            *error = std::string("mmap: ") + strerror(errno);
            return false;
        }
        m_Buffers.push_back(mapped);

        if (m_Api.control(m_Fd, VIDIOC_QBUF, &buffer) != 0) {
            *error = std::string("VIDIOC_QBUF: ") + strerror(errno);
            return false;
        }
    }

    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (m_Api.control(m_Fd, VIDIOC_STREAMON, &type) != 0) {
        *error = std::string("VIDIOC_STREAMON: ") + strerror(errno);
        return false;
    }
    m_Streaming = true;

    if (m_Mode.format == V4L2_PIX_FMT_MJPEG) {
        m_Jpeg = new CamJpeg();
    }
    return true;
}

int CamV4l2::read(CamFrame* frame, int timeoutMs)
{
    if (m_Fd < 0 || !m_Streaming) {
        return -1;
    }

    Uint32 started = SDL_GetTicks();
    for (;;) {
        int passed = (int)(SDL_GetTicks() - started);
        int ready = m_Api.wait(m_Fd, std::max(0, timeoutMs - passed));
        if (ready < 0) {
            return -1;
        }
        if (ready == 0) {
            return 0;
        }

        v4l2_buffer buffer;
        memset(&buffer, 0, sizeof(buffer));
        buffer.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buffer.memory = V4L2_MEMORY_MMAP;
        if (m_Api.control(m_Fd, VIDIOC_DQBUF, &buffer) != 0) {
            if (errno == EAGAIN) {
                if ((int)(SDL_GetTicks() - started) >= timeoutMs) {
                    return 0;
                }
                continue;
            }
            // ENODEV: taken out of the computer
            return -1;
        }
        if (buffer.index >= m_Buffers.size()) {
            return -1;
        }

        const Buffer& mapped = m_Buffers[buffer.index];
        size_t length = std::min<size_t>(buffer.bytesused, mapped.length);
        bool good = (buffer.flags & V4L2_BUF_FLAG_ERROR) == 0 && length > 0;
        CamFrame* target = m_Mode.width > m_Limits.width || m_Mode.height > m_Limits.height ? &m_Large : frame;

        if (good && m_Mode.format == V4L2_PIX_FMT_YUYV) {
            good = length >= (size_t)m_Stride * (m_Mode.height - 1) + (size_t)m_Mode.width * 2;
            if (good) {
                CamConvert::fromYuyv((const uint8_t*)mapped.at, m_Stride, m_Mode.width, m_Mode.height, target);
            }
        }
        else if (good) {
            good = m_Jpeg != nullptr && m_Jpeg->decode((const uint8_t*)mapped.at, length, target);
            // What is in the picture counts, not what the camera said it would be
            if (good && (target->width > m_Limits.width || target->height > m_Limits.height) && target != &m_Large) {
                m_Large = *target;
                target = &m_Large;
            }
        }

        // The camera has its buffer back before anything else
        if (m_Api.control(m_Fd, VIDIOC_QBUF, &buffer) != 0) {
            return -1;
        }

        if (!good) {
            // A picture that was spoilt on its way is passed over; a camera that gives
            // nothing else is of no use
            if (++m_Unreadable >= 60) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Camera: %s gives pictures that cannot be read", m_Path.c_str());
                return -1;
            }
            if ((int)(SDL_GetTicks() - started) >= timeoutMs) {
                return 0;
            }
            continue;
        }
        m_Unreadable = 0;

        if (target == &m_Large) {
            CamConvert::fit(m_Large, m_Limits.width, m_Limits.height, frame);
        }
        frame->timestampMs = SDL_GetTicks();
        return 1;
    }
}

void CamV4l2::release()
{
    if (m_Streaming) {
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        m_Api.control(m_Fd, VIDIOC_STREAMOFF, &type);
        m_Streaming = false;
    }
    for (const Buffer& buffer : m_Buffers) {
        m_Api.unmap(buffer.at, buffer.length);
    }
    m_Buffers.clear();

    delete m_Jpeg;
    m_Jpeg = nullptr;

    if (m_Fd >= 0) {
        m_Api.close(m_Fd);
        m_Fd = -1;
    }
}

void CamV4l2::close()
{
    release();
}

#pragma once

#include "camjpeg.h"
#include "camsource.h"

#include <sys/types.h>

#include <functional>
#include <vector>

// The system as the camera needs it: the tests have a made-up one with made-up cameras
struct V4l2Api
{
    // The descriptor, or -1
    std::function<int(const char* path)> open;
    std::function<void(int fd)> close;
    // 0 or -1 with errno, as ioctl() itself. A call that was interrupted is made again
    std::function<int(int fd, unsigned long request, void* argument)> control;
    // nullptr when it could not be done
    std::function<void*(int fd, size_t length, off_t offset)> map;
    std::function<void(void* at, size_t length)> unmap;
    // More than 0: there is a picture to take. 0: none in that time. Less: the device is gone
    std::function<int(int fd, int timeoutMs)> wait;

    static V4l2Api system();
};

// A camera of Linux (Video4Linux2). The first of /dev/video0, /dev/video1 and so on that
// gives pictures this program can read, or the one GORIZONTVS_CAM_DEVICE names.
//
// Of what the camera can give, the largest picture that is within the limits and comes at
// least 15 times in a second, or as often as the limits say when that is less. Cameras give
// such pictures as JPEG as a rule; the ones that are not compressed (YUYV) are taken when
// they are as large and as frequent. A camera that has nothing within the limits gives its
// smallest picture, which is made smaller here.
class CamV4l2 : public CamSource
{
public:
    CamV4l2();
    explicit CamV4l2(const V4l2Api& api);
    ~CamV4l2() override;

    bool open(const CamLimits& limits, int* fps, std::string* error) override;
    int read(CamFrame* frame, int timeoutMs) override;
    void close() override;
    std::string description() const override;

private:
    struct Mode
    {
        unsigned int format = 0;
        int width = 0;
        int height = 0;
        int fps = 0;
    };

    struct Buffer
    {
        void* at = nullptr;
        size_t length = 0;
    };

    bool openDevice(const std::string& path, const CamLimits& limits, std::string* error);
    std::vector<Mode> modes(int fd, const CamLimits& limits);
    int bestFps(int fd, unsigned int format, int width, int height);
    static bool better(const Mode& one, const Mode& other, const CamLimits& limits);
    bool startStream(std::string* error);
    void release();

    V4l2Api m_Api;
    int m_Fd;
    std::string m_Path;
    std::string m_Name;
    Mode m_Mode;
    int m_Stride;
    CamLimits m_Limits;
    std::vector<Buffer> m_Buffers;
    bool m_Streaming;
    CamJpeg* m_Jpeg;
    CamFrame m_Large;
    int m_Unreadable;
};

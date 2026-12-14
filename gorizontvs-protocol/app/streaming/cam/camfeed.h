#pragma once

#include "cammailbox.h"

#include <mutex>

// What is common to the cameras of Windows and macOS: the system gives a picture on a
// thread of its own, here it is made into what the encoder takes, made smaller when it is
// larger than the host wants, and kept for the one who sends it.
//
// The pictures are given by one thread at a time; they are taken by another.
class CamFeed
{
public:
    // From now on the pictures are taken in, not larger than the limits say
    void start(const CamLimits& limits);

    // No picture is taken in any more: what the system still gives is dropped. When this
    // returns, no picture is being made
    void stop();

    // A picture of the system, see CamConvert for what they are. The time it was taken at:
    // milliseconds of SDL_GetTicks()
    void nv12(const uint8_t* luma, int lumaStride, const uint8_t* chroma, int chromaStride,
              int width, int height, bool fullRange, uint32_t timestampMs);
    void yuyv(const uint8_t* data, int stride, int width, int height, uint32_t timestampMs);

    // The camera is gone
    void fail();

    // As CamSource::read()
    int take(CamFrame* frame, int timeoutMs);

    // How many pictures were not taken in time and how many were no pictures at all
    int dropped();
    int refused();

private:
    bool usable(int width, int height) const;
    void deliver(uint32_t timestampMs);

    std::mutex m_Mutex;
    bool m_Running = false;
    CamLimits m_Limits;
    CamFrame m_Large;
    CamFrame m_Ready;
    int m_Refused = 0;
    CamMailbox m_Mailbox;
};

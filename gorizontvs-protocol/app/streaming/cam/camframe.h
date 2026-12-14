#pragma once

#include <cstdint>
#include <vector>

// A picture of the camera as the encoder takes it: I420, the brightness from 16 to 235 and
// the colour from 16 to 240 (the "limited range" of BT.601). The width and the height are
// even, and the rows have no padding.
struct CamFrame
{
    int width = 0;
    int height = 0;
    // When it was taken, milliseconds of SDL_GetTicks()
    uint32_t timestampMs = 0;
    std::vector<uint8_t> y;
    std::vector<uint8_t> u;
    std::vector<uint8_t> v;

    // Makes room for a picture of this size; what was there is not kept
    void resize(int newWidth, int newHeight)
    {
        width = newWidth;
        height = newHeight;
        y.resize((size_t)width * height);
        u.resize((size_t)(width / 2) * (height / 2));
        v.resize((size_t)(width / 2) * (height / 2));
    }
};

// What the picture may be at most: the host says it, see LiGetCameraRequest()
struct CamLimits
{
    int width = 1280;
    int height = 720;
    int fps = 30;
    int kbps = 1200;

    bool operator==(const CamLimits& other) const
    {
        return width == other.width && height == other.height && fps == other.fps && kbps == other.kbps;
    }
    bool operator!=(const CamLimits& other) const
    {
        return !(*this == other);
    }
};

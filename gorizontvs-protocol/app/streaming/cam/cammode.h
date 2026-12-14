#pragma once

#include "camframe.h"

#include <vector>

// What a camera can give: pictures of one size, so many in a second. The cameras of Windows
// and macOS are chosen by it (the camera of Linux has the same rule of its own in CamV4l2).
struct CamMode
{
    int width = 0;
    int height = 0;
    int fps = 0;
    // The pictures come compressed (JPEG) and are opened by the system
    bool compressed = false;
    // Which one of the camera it is: what the system knows it by
    int index = -1;
};

namespace CamModes {

// Whether the first is to be taken rather than the second. Of what the camera can give,
// the largest picture that is within the limits and comes at least 15 times in a second, or
// as often as the limits say when that is less; then the one that comes more often; then
// the one that is not compressed. A camera that has nothing within the limits gives its
// smallest picture, which is made smaller afterwards
bool better(const CamMode& one, const CamMode& other, const CamLimits& limits);

// The modes that can be used at all, the best first. Those that are no picture (a size
// below 16 or above 8192, no frames) are left out
std::vector<CamMode> sorted(const std::vector<CamMode>& modes, const CamLimits& limits);

// As often as the camera is to be asked for pictures: what the mode gives, and not more
// than the limits say
int wantedFps(const CamMode& mode, const CamLimits& limits);

}

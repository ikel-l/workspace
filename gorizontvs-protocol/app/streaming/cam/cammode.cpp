#include "cammode.h"

#include <algorithm>

namespace CamModes {

namespace {

// A camera that gives fewer pictures in a second is a poor one to look at
const int kGoodFps = 15;

}

bool better(const CamMode& one, const CamMode& other, const CamLimits& limits)
{
    auto rank = [&limits](const CamMode& mode, long long values[5]) {
        bool fits = mode.width <= limits.width && mode.height <= limits.height;
        int fps = std::min(mode.fps, limits.fps);
        long long area = (long long)mode.width * mode.height;
        values[0] = fits ? 1 : 0;
        values[1] = fps >= std::min(kGoodFps, limits.fps) ? 1 : 0;
        // Within the limits the largest, outside of them the smallest
        values[2] = fits ? area : -area;
        values[3] = fps;
        // Nothing is lost in a picture that was not compressed
        values[4] = mode.compressed ? 0 : 1;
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

std::vector<CamMode> sorted(const std::vector<CamMode>& modes, const CamLimits& limits)
{
    std::vector<CamMode> usable;
    for (const CamMode& mode : modes) {
        if (mode.width >= 16 && mode.height >= 16 && mode.width <= 8192 && mode.height <= 8192 && mode.fps >= 1) {
            usable.push_back(mode);
        }
    }
    std::stable_sort(usable.begin(), usable.end(), [&limits](const CamMode& one, const CamMode& other) {
        return better(one, other, limits);
    });
    return usable;
}

int wantedFps(const CamMode& mode, const CamLimits& limits)
{
    return std::max(1, std::min(mode.fps, limits.fps));
}

}

#include "camconvert.h"

#include <algorithm>
#include <cstring>

namespace CamConvert {

namespace {

// From the full range to the limited one
struct Ranges
{
    uint8_t luma[256];
    uint8_t chroma[256];

    Ranges()
    {
        for (int i = 0; i < 256; i++) {
            luma[i] = (uint8_t)(16 + (i * 219 + 127) / 255);
            chroma[i] = (uint8_t)(128 + ((i - 128) * 224 + (i >= 128 ? 127 : -127)) / 255);
        }
    }
};

const Ranges& ranges()
{
    static const Ranges kRanges;
    return kRanges;
}

}

void fromYuyv(const uint8_t* data, int stride, int width, int height, CamFrame* frame)
{
    width &= ~1;
    height &= ~1;
    frame->resize(width, height);

    for (int row = 0; row < height; row++) {
        const uint8_t* from = data + (size_t)row * stride;
        uint8_t* to = frame->y.data() + (size_t)row * width;
        for (int column = 0; column < width; column++) {
            to[column] = from[2 * column];
        }
    }

    // The colour of two rows is one row of the frame
    for (int row = 0; row < height / 2; row++) {
        const uint8_t* upper = data + (size_t)(2 * row) * stride;
        const uint8_t* lower = upper + stride;
        uint8_t* u = frame->u.data() + (size_t)row * (width / 2);
        uint8_t* v = frame->v.data() + (size_t)row * (width / 2);
        for (int column = 0; column < width / 2; column++) {
            u[column] = (uint8_t)((upper[4 * column + 1] + lower[4 * column + 1] + 1) / 2);
            v[column] = (uint8_t)((upper[4 * column + 3] + lower[4 * column + 3] + 1) / 2);
        }
    }
}

void fromNv12(const uint8_t* luma, int lumaStride, const uint8_t* chroma, int chromaStride,
              int width, int height, bool fullRange, CamFrame* frame)
{
    width &= ~1;
    height &= ~1;
    frame->resize(width, height);
    const Ranges& range = ranges();

    for (int row = 0; row < height; row++) {
        const uint8_t* from = luma + (size_t)row * lumaStride;
        uint8_t* to = frame->y.data() + (size_t)row * width;
        if (fullRange) {
            for (int column = 0; column < width; column++) {
                to[column] = range.luma[from[column]];
            }
        } else {
            memcpy(to, from, (size_t)width);
        }
    }

    for (int row = 0; row < height / 2; row++) {
        const uint8_t* from = chroma + (size_t)row * chromaStride;
        uint8_t* u = frame->u.data() + (size_t)row * (width / 2);
        uint8_t* v = frame->v.data() + (size_t)row * (width / 2);
        for (int column = 0; column < width / 2; column++) {
            uint8_t first = from[2 * column];
            uint8_t second = from[2 * column + 1];
            u[column] = fullRange ? range.chroma[first] : first;
            v[column] = fullRange ? range.chroma[second] : second;
        }
    }
}

int nv12Rows(size_t length, int stride, int height)
{
    if (stride <= 0 || height <= 0) {
        return 0;
    }
    size_t rows = (size_t)height;
    if (length < rows * (size_t)stride + (rows / 2) * (size_t)stride) {
        return 0;
    }
    // The height kept a multiple of 16: the piece is exactly as long as such a picture
    size_t padded = (rows + 15) / 16 * 16;
    if (padded != rows && length == padded * (size_t)stride * 3 / 2) {
        return (int)padded;
    }
    return (int)rows;
}

void fromPlanar(const uint8_t* const planes[3], const int strides[3], int width, int height,
                int shiftAcross, int shiftDown, bool fullRange, CamFrame* frame)
{
    width &= ~1;
    height &= ~1;
    frame->resize(width, height);

    const Ranges& range = ranges();

    for (int row = 0; row < height; row++) {
        const uint8_t* from = planes[0] + (size_t)row * strides[0];
        uint8_t* to = frame->y.data() + (size_t)row * width;
        if (fullRange) {
            for (int column = 0; column < width; column++) {
                to[column] = range.luma[from[column]];
            }
        }
        else {
            memcpy(to, from, (size_t)width);
        }
    }

    if (planes[1] == nullptr || planes[2] == nullptr) {
        std::fill(frame->u.begin(), frame->u.end(), (uint8_t)128);
        std::fill(frame->v.begin(), frame->v.end(), (uint8_t)128);
        return;
    }

    // A sample of the frame is the mean of the samples it covers: one, two or four
    int across = shiftAcross != 0 ? 1 : 2;
    int down = shiftDown != 0 ? 1 : 2;
    for (int plane = 1; plane <= 2; plane++) {
        uint8_t* to = plane == 1 ? frame->u.data() : frame->v.data();
        for (int row = 0; row < height / 2; row++) {
            const uint8_t* from = planes[plane] + (size_t)(row * down) * strides[plane];
            for (int column = 0; column < width / 2; column++) {
                int sum = 0;
                for (int i = 0; i < down; i++) {
                    for (int j = 0; j < across; j++) {
                        sum += from[(size_t)i * strides[plane] + column * across + j];
                    }
                }
                int value = (sum + across * down / 2) / (across * down);
                *to++ = fullRange ? range.chroma[value] : (uint8_t)value;
            }
        }
    }
}

void fit(const CamFrame& from, int maxWidth, int maxHeight, CamFrame* to)
{
    if (from.width <= maxWidth && from.height <= maxHeight) {
        *to = from;
        return;
    }

    // The same proportions, even numbers, and not less than the encoder takes
    int width = maxWidth;
    int height = (int)((long long)from.height * maxWidth / from.width);
    if (height > maxHeight) {
        height = maxHeight;
        width = (int)((long long)from.width * maxHeight / from.height);
    }
    width = std::max(16, width & ~1);
    height = std::max(16, height & ~1);

    to->resize(width, height);
    to->timestampMs = from.timestampMs;

    // The mean of the points a point of the smaller picture covers
    auto shrink = [](const std::vector<uint8_t>& source, int sourceWidth, int sourceHeight,
                     std::vector<uint8_t>& target, int targetWidth, int targetHeight) {
        for (int row = 0; row < targetHeight; row++) {
            int top = (int)((long long)row * sourceHeight / targetHeight);
            int bottom = std::max(top + 1, (int)((long long)(row + 1) * sourceHeight / targetHeight));
            for (int column = 0; column < targetWidth; column++) {
                int left = (int)((long long)column * sourceWidth / targetWidth);
                int right = std::max(left + 1, (int)((long long)(column + 1) * sourceWidth / targetWidth));
                int sum = 0;
                for (int y = top; y < bottom; y++) {
                    const uint8_t* line = source.data() + (size_t)y * sourceWidth;
                    for (int x = left; x < right; x++) {
                        sum += line[x];
                    }
                }
                int count = (bottom - top) * (right - left);
                target[(size_t)row * targetWidth + column] = (uint8_t)((sum + count / 2) / count);
            }
        }
    };

    shrink(from.y, from.width, from.height, to->y, width, height);
    shrink(from.u, from.width / 2, from.height / 2, to->u, width / 2, height / 2);
    shrink(from.v, from.width / 2, from.height / 2, to->v, width / 2, height / 2);
}

}

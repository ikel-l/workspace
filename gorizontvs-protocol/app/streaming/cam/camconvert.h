#pragma once

#include "camframe.h"

#include <cstdint>

// What the cameras give, made into what the encoder takes: see CamFrame. A picture with an
// odd width or height loses its last column or row.
namespace CamConvert {

// YUYV (YUY2): two bytes for a point, the colour for every two points of a row. As the
// cameras give it, with the limited range
void fromYuyv(const uint8_t* data, int stride, int width, int height, CamFrame* frame);

// NV12: a plane of brightness and a plane of colour half as wide and half as high, where
// U and V of a point follow each other. As Windows and macOS give the pictures of a camera
void fromNv12(const uint8_t* luma, int lumaStride, const uint8_t* chroma, int chromaStride,
              int width, int height, bool fullRange, CamFrame* frame);

// Where the colour of an NV12 picture begins when it comes in one piece of memory: after as
// many rows as the picture is high, or after more when the one who made it keeps the height
// a multiple of 16. The count of rows before the colour; 0: the piece is too short for the
// picture
int nv12Rows(size_t length, int stride, int height);

// Three planes, 8 bits a sample, the colour planes smaller by the shifts (0 or 1 across,
// 0 or 1 down). No colour planes: a grey picture. Full range: 0 to 255, as JPEG has it
void fromPlanar(const uint8_t* const planes[3], const int strides[3], int width, int height,
                int shiftAcross, int shiftDown, bool fullRange, CamFrame* frame);

// A smaller picture, not larger than the given size, with the same proportions. The same
// picture when it is not larger already
void fit(const CamFrame& from, int maxWidth, int maxHeight, CamFrame* to);

}

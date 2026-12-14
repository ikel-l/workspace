#include "camencoder.h"

#include "camvp8.h"

#include <Limelight.h>

unsigned int CamEncoder::codecs()
{
    return LI_CAMERA_CODEC_BIT(LI_CAMERA_CODEC_VP8);
}

std::unique_ptr<CamEncoder> CamEncoder::make(int codec)
{
    switch (codec) {
    case LI_CAMERA_CODEC_VP8:
        return std::unique_ptr<CamEncoder>(new CamVp8());
    default:
        return std::unique_ptr<CamEncoder>();
    }
}

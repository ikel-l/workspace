#pragma once

#include "camframe.h"

#include <cstdint>
#include <memory>
#include <vector>

// Makes compressed frames of the pictures of the camera, a frame of a picture, each one made
// of the frame before it only. A key frame only as the first one and when asked for: the
// host asks when it has lost something.
//
// The bit rate is held with the size of the frames, and with frames that are not made at
// all when the picture changes too much for it.
//
// How the pictures are compressed is agreed on with the host, see LiGetCameraCodec(): there
// is an encoder of this kind for every codec this program has. VP8 for now, see camvp8.h.
class CamEncoder
{
public:
    virtual ~CamEncoder()
    {
    }

    // The codecs this program has an encoder for: the bits LI_CAMERA_CODEC_BIT()
    static unsigned int codecs();

    // The encoder for the codec with this number, LI_CAMERA_CODEC_*; none when this program
    // has no such
    static std::unique_ptr<CamEncoder> make(int codec);

    // The number of the codec, as it is written into every piece that is sent
    virtual int codec() const = 0;

    // For the log: the codec and what makes it
    virtual const char* name() const = 0;

    // For pictures of this size. False: there is no encoder
    virtual bool start(int width, int height, int fps, int kbps) = 0;
    virtual void stop() = 0;

    virtual bool isStarted() const = 0;

    // Of the pictures it was started for
    virtual int width() const = 0;
    virtual int height() const = 0;

    // The next frame needs no frame before it
    virtual void requestKeyFrame() = 0;

    // Makes a frame of a picture. The frame is empty when the picture was passed over to
    // hold the bit rate. False: the picture is not what the encoder was started for, or
    // the encoder failed
    virtual bool encode(const CamFrame& picture, std::vector<uint8_t>* frame, bool* key) = 0;
};

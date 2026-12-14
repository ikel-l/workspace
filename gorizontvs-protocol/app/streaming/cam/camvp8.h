#pragma once

#include "camencoder.h"

struct vpx_codec_ctx;

// Makes VP8 of the pictures of the camera with libvpx. A frame is what the encoder gives
// for a picture, as it is: VP8 has no frames made of the frames after them, and a frame
// needs nothing but the frames before it, back to a key frame.
class CamVp8 : public CamEncoder
{
public:
    CamVp8();
    ~CamVp8() override;

    int codec() const override;
    const char* name() const override;

    bool start(int width, int height, int fps, int kbps) override;
    void stop() override;

    bool isStarted() const override
    {
        return m_Context != nullptr;
    }

    int width() const override
    {
        return m_Width;
    }
    int height() const override
    {
        return m_Height;
    }

    void requestKeyFrame() override
    {
        m_KeyWanted = true;
    }

    bool encode(const CamFrame& picture, std::vector<uint8_t>* frame, bool* key) override;

private:
    CamVp8(const CamVp8&) = delete;
    CamVp8& operator=(const CamVp8&) = delete;

    vpx_codec_ctx* m_Context;
    int m_Width;
    int m_Height;
    bool m_KeyWanted;
    // The number of the picture: the clock of the encoder
    int64_t m_Number;
};

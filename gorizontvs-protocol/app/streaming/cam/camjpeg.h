#pragma once

#include "camframe.h"

#include <cstddef>
#include <cstdint>
#include <vector>

struct AVCodecContext;
struct AVFrame;
struct AVPacket;

// The pictures most cameras give at their full size and rate are JPEG ones ("Motion JPEG").
// They are read with the FFmpeg this program shows the stream with. In a build without
// FFmpeg there is no reader, and the camera is asked for pictures that are not compressed.
class CamJpeg
{
public:
    CamJpeg();
    ~CamJpeg();

    // Whether this build can read them at all
    static bool isSupported();

    // False: not a picture that can be read; the next one may be
    bool decode(const uint8_t* data, size_t length, CamFrame* frame);

private:
    CamJpeg(const CamJpeg&) = delete;
    CamJpeg& operator=(const CamJpeg&) = delete;

    AVCodecContext* m_Context;
    AVFrame* m_Picture;
    AVPacket* m_Packet;
    std::vector<uint8_t> m_Buffer;
};

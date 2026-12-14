#include "camjpeg.h"

#include "camconvert.h"

#ifdef HAVE_FFMPEG

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/pixdesc.h>
}

#include <cstring>

CamJpeg::CamJpeg()
    : m_Context(nullptr),
      m_Picture(nullptr),
      m_Packet(nullptr)
{
    const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_MJPEG);
    if (codec == nullptr) {
        return;
    }

    m_Context = avcodec_alloc_context3(codec);
    m_Picture = av_frame_alloc();
    m_Packet = av_packet_alloc();
    if (m_Context == nullptr || m_Picture == nullptr || m_Packet == nullptr) {
        return;
    }

    // One picture in, one picture out
    m_Context->thread_count = 1;
    m_Context->flags |= AV_CODEC_FLAG_LOW_DELAY;
    if (avcodec_open2(m_Context, codec, nullptr) < 0) {
        avcodec_free_context(&m_Context);
    }
}

CamJpeg::~CamJpeg()
{
    if (m_Context != nullptr) {
        avcodec_free_context(&m_Context);
    }
    av_frame_free(&m_Picture);
    av_packet_free(&m_Packet);
}

bool CamJpeg::isSupported()
{
    return avcodec_find_decoder(AV_CODEC_ID_MJPEG) != nullptr;
}

bool CamJpeg::decode(const uint8_t* data, size_t length, CamFrame* frame)
{
    if (m_Context == nullptr || m_Picture == nullptr || m_Packet == nullptr || data == nullptr ||
            length == 0 || length > (size_t)(64 * 1024 * 1024)) {
        return false;
    }

    // FFmpeg reads a little past the end
    m_Buffer.assign(length + AV_INPUT_BUFFER_PADDING_SIZE, 0);
    memcpy(m_Buffer.data(), data, length);

    av_packet_unref(m_Packet);
    m_Packet->data = m_Buffer.data();
    m_Packet->size = (int)length;

    if (avcodec_send_packet(m_Context, m_Packet) < 0) {
        // What is left of a picture that could not be read is of no use to the next one
        avcodec_flush_buffers(m_Context);
        return false;
    }

    bool good = false;
    while (avcodec_receive_frame(m_Context, m_Picture) == 0) {
        const AVPixFmtDescriptor* format = av_pix_fmt_desc_get((AVPixelFormat)m_Picture->format);
        bool planar = format != nullptr && (format->flags & AV_PIX_FMT_FLAG_RGB) == 0 &&
                (format->flags & AV_PIX_FMT_FLAG_BITSTREAM) == 0 && format->comp[0].depth == 8 &&
                (format->nb_components == 1 || (format->nb_components == 3 && (format->flags & AV_PIX_FMT_FLAG_PLANAR) != 0)) &&
                format->log2_chroma_w <= 1 && format->log2_chroma_h <= 1;
        if (planar && m_Picture->width >= 16 && m_Picture->height >= 16 && m_Picture->linesize[0] > 0) {
            bool colour = format->nb_components == 3;
            const uint8_t* planes[3] = {m_Picture->data[0], colour ? m_Picture->data[1] : nullptr,
                                        colour ? m_Picture->data[2] : nullptr};
            int strides[3] = {m_Picture->linesize[0], m_Picture->linesize[1], m_Picture->linesize[2]};

            // JPEG has the full range, whatever name FFmpeg gives to the format
            bool full = m_Picture->color_range != AVCOL_RANGE_MPEG;
            CamConvert::fromPlanar(planes, strides, m_Picture->width, m_Picture->height,
                                   format->log2_chroma_w, format->log2_chroma_h, full, frame);
            good = true;
        }
        av_frame_unref(m_Picture);
    }
    return good;
}

#else

CamJpeg::CamJpeg()
    : m_Context(nullptr),
      m_Picture(nullptr),
      m_Packet(nullptr)
{
}

CamJpeg::~CamJpeg()
{
}

bool CamJpeg::isSupported()
{
    return false;
}

bool CamJpeg::decode(const uint8_t*, size_t, CamFrame*)
{
    return false;
}

#endif

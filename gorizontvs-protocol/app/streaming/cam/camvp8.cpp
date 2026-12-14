#include "camvp8.h"

#include <Limelight.h>

#include <SDL.h>

#include <vpx/vp8cx.h>
#include <vpx/vpx_encoder.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

CamVp8::CamVp8()
    : m_Context(nullptr),
      m_Width(0),
      m_Height(0),
      m_KeyWanted(false),
      m_Number(0)
{
}

CamVp8::~CamVp8()
{
    stop();
}

int CamVp8::codec() const
{
    return LI_CAMERA_CODEC_VP8;
}

const char* CamVp8::name() const
{
    static char text[64];
    snprintf(text, sizeof(text), "VP8 (libvpx %s)", vpx_codec_version_str());
    return text;
}

bool CamVp8::start(int width, int height, int fps, int kbps)
{
    stop();

    if (width < 16 || height < 16 || (width & 1) != 0 || (height & 1) != 0 || fps < 1 || kbps < 1) {
        return false;
    }

    // A frame is sent in LI_CAMERA_MAX_PIECES pieces at most, and the encoder makes a frame
    // some times longer than it was told to when the picture is a hard one. So a frame, the
    // first one and a key frame are all told to be a third of that at most: with few
    // pictures in a second, or many bits, there would be more for each
    const int most = LI_CAMERA_MAX_PIECE * LI_CAMERA_MAX_PIECES / 3 * 8 / 1000;
    kbps = std::min(kbps, fps * most);
    // A key frame: so many times a usual frame, in percent. A quarter of a second's worth,
    // four frames' worth at most: it is sent with the keys and the pointer, which must not
    // wait for it
    int keyPercent = std::max(100, std::min(std::min(25 * fps, 400), 100 * most * fps / kbps));
    // The first frame is given half of what is said to be there at the start, in milliseconds
    int initialMs = std::max(100, std::min(500, 2 * 1000 * most / kbps));

    vpx_codec_enc_cfg_t config;
    if (vpx_codec_enc_config_default(vpx_codec_vp8_cx(), &config, 0) != VPX_CODEC_OK) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Camera: the VP8 encoder could not be made");
        return false;
    }

    config.g_w = (unsigned int)width;
    config.g_h = (unsigned int)height;
    // The clock is the number of the picture
    config.g_timebase.num = 1;
    config.g_timebase.den = fps;
    // A frame for every picture at once, nothing is held back to look ahead
    config.g_pass = VPX_RC_ONE_PASS;
    config.g_lag_in_frames = 0;
    // One thread: the pictures are small
    config.g_threads = 1;
    // The host asks for a key frame when it has lost something: nothing is spent on
    // frames that could be read without the ones before them
    config.g_error_resilient = 0;
    // A key frame only when asked for
    config.kf_mode = VPX_KF_DISABLED;

    // So many bits in a second and not more, whatever the picture is
    config.rc_end_usage = VPX_CBR;
    config.rc_target_bitrate = (unsigned int)kbps;
    config.rc_min_quantizer = 4;
    config.rc_max_quantizer = 56;
    config.rc_undershoot_pct = 100;
    config.rc_overshoot_pct = 15;
    config.rc_buf_initial_sz = (unsigned int)initialMs;
    config.rc_buf_optimal_sz = 600;
    config.rc_buf_sz = 1000;
    // A frame that would take too much is not made at all
    config.rc_dropframe_thresh = 30;
    // The pictures stay as large as they are
    config.rc_resize_allowed = 0;

    vpx_codec_ctx* context = new vpx_codec_ctx;
    memset(context, 0, sizeof(*context));
    if (vpx_codec_enc_init(context, vpx_codec_vp8_cx(), &config, 0) != VPX_CODEC_OK) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                     "Camera: the VP8 encoder does not take %dx%d, %d frames and %d kbit in a second: %s",
                     width, height, fps, kbps, vpx_codec_error(context));
        delete context;
        return false;
    }

    // As fast as the pictures come, on any computer
    vpx_codec_control(context, VP8E_SET_CPUUSED, -6);
    vpx_codec_control(context, VP8E_SET_STATIC_THRESHOLD, 1);
    vpx_codec_control(context, VP8E_SET_NOISE_SENSITIVITY, 0);
    // A frame is one piece of data
    vpx_codec_control(context, VP8E_SET_TOKEN_PARTITIONS, 0);
    vpx_codec_control(context, VP8E_SET_MAX_INTRA_BITRATE_PCT, keyPercent);

    m_Context = context;
    m_Width = width;
    m_Height = height;
    // The first frame is a key frame by itself
    m_KeyWanted = false;
    m_Number = 0;
    return true;
}

void CamVp8::stop()
{
    if (m_Context != nullptr) {
        vpx_codec_destroy(m_Context);
        delete m_Context;
        m_Context = nullptr;
    }
}

bool CamVp8::encode(const CamFrame& picture, std::vector<uint8_t>* frame, bool* key)
{
    frame->clear();
    *key = false;

    if (m_Context == nullptr || picture.width != m_Width || picture.height != m_Height ||
            picture.y.size() != (size_t)m_Width * m_Height ||
            picture.u.size() != (size_t)(m_Width / 2) * (m_Height / 2) ||
            picture.v.size() != picture.u.size()) {
        return false;
    }

    // The picture where it is: nothing is copied
    vpx_image_t image;
    if (vpx_img_wrap(&image, VPX_IMG_FMT_I420, (unsigned int)m_Width, (unsigned int)m_Height, 1,
                     const_cast<unsigned char*>(picture.y.data())) == nullptr) {
        return false;
    }
    image.planes[VPX_PLANE_Y] = const_cast<unsigned char*>(picture.y.data());
    image.planes[VPX_PLANE_U] = const_cast<unsigned char*>(picture.u.data());
    image.planes[VPX_PLANE_V] = const_cast<unsigned char*>(picture.v.data());
    image.stride[VPX_PLANE_Y] = m_Width;
    image.stride[VPX_PLANE_U] = m_Width / 2;
    image.stride[VPX_PLANE_V] = m_Width / 2;

    // Asked for again until it is made: a picture that is passed over to hold the bit rate
    // must not take the key frame with it
    vpx_enc_frame_flags_t flags = m_KeyWanted ? VPX_EFLAG_FORCE_KF : 0;
    if (vpx_codec_encode(m_Context, &image, m_Number++, 1, flags, VPX_DL_REALTIME) != VPX_CODEC_OK) {
        return false;
    }

    vpx_codec_iter_t at = nullptr;
    const vpx_codec_cx_pkt_t* packet;
    while ((packet = vpx_codec_get_cx_data(m_Context, &at)) != nullptr) {
        if (packet->kind != VPX_CODEC_CX_FRAME_PKT) {
            continue;
        }
        const uint8_t* bytes = (const uint8_t*)packet->data.frame.buf;
        frame->insert(frame->end(), bytes, bytes + packet->data.frame.sz);
        if ((packet->data.frame.flags & VPX_FRAME_IS_KEY) != 0) {
            *key = true;
        }
    }

    if (*key) {
        m_KeyWanted = false;
    }
    return true;
}

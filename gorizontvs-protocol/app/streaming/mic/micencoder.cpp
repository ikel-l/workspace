#include "micencoder.h"

#include <opus.h>

#include <algorithm>
#include <cstring>

MicEncoder::MicEncoder()
    : m_Encoder(nullptr),
      m_PendingCount(0),
      m_NextFrame(0),
      m_FramesMade(0)
{
    int error = OPUS_OK;
    OpusEncoder* encoder = opus_encoder_create(SampleRate, 1, OPUS_APPLICATION_VOIP, &error);
    if (encoder == nullptr || error != OPUS_OK) {
        if (encoder != nullptr) {
            opus_encoder_destroy(encoder);
        }
        return;
    }

    opus_encoder_ctl(encoder, OPUS_SET_BITRATE(Bitrate));
    opus_encoder_ctl(encoder, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    // The size of a frame follows the sound, within what a packet takes
    opus_encoder_ctl(encoder, OPUS_SET_VBR(1));
    opus_encoder_ctl(encoder, OPUS_SET_VBR_CONSTRAINT(1));
    opus_encoder_ctl(encoder, OPUS_SET_INBAND_FEC(1));
    opus_encoder_ctl(encoder, OPUS_SET_PACKET_LOSS_PERC(ExpectedLossPercent));
    // Every frame is sent: the host tells a pause from a loss by the numbers alone
    opus_encoder_ctl(encoder, OPUS_SET_DTX(0));

    m_Encoder = encoder;
}

MicEncoder::~MicEncoder()
{
    if (m_Encoder != nullptr) {
        opus_encoder_destroy(m_Encoder);
    }
}

void MicEncoder::restart()
{
    m_PendingCount = 0;
    if (m_Encoder != nullptr) {
        opus_encoder_ctl(m_Encoder, OPUS_RESET_STATE);
    }
}

void MicEncoder::feed(const int16_t* samples, int count, const Sink& sink)
{
    if (m_Encoder == nullptr || samples == nullptr) {
        return;
    }

    while (count > 0) {
        if (m_PendingCount == 0 && count >= FrameSamples) {
            // A whole frame, no need to copy it
            encode(samples, sink);
            samples += FrameSamples;
            count -= FrameSamples;
            continue;
        }

        int taken = std::min(count, FrameSamples - m_PendingCount);
        memcpy(m_Pending + m_PendingCount, samples, taken * sizeof(int16_t));
        m_PendingCount += taken;
        samples += taken;
        count -= taken;

        if (m_PendingCount == FrameSamples) {
            m_PendingCount = 0;
            encode(m_Pending, sink);
        }
    }
}

void MicEncoder::encode(const int16_t* frame, const Sink& sink)
{
    unsigned char packet[MaxPacketLength];

    // The number goes up also when the frame could not be encoded: the host sees a frame
    // that is missing, which is what happened
    uint32_t number = m_NextFrame++;
    packet[0] = (unsigned char)(number & 0xFF);
    packet[1] = (unsigned char)((number >> 8) & 0xFF);
    packet[2] = (unsigned char)((number >> 16) & 0xFF);
    packet[3] = (unsigned char)((number >> 24) & 0xFF);

    opus_int32 length = opus_encode(m_Encoder, frame, FrameSamples,
                                    packet + HeaderLength, MaxPacketLength - HeaderLength);
    if (length <= 0) {
        return;
    }

    m_FramesMade++;
    if (sink) {
        sink((const char*)packet, HeaderLength + (int)length);
    }
}

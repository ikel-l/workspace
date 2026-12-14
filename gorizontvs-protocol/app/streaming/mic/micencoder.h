#pragma once

#include <cstdint>
#include <functional>

struct OpusEncoder;

// Makes of the sound of a microphone the packets the host takes, see LiSendMicrophoneData():
// the number of the frame, 32 bits, little-endian, and one Opus frame of 20 ms after it.
//
// The sound comes in pieces of any length, 48 kHz, mono, 16 bits. Knows nothing about where
// it comes from and where the packets go.
class MicEncoder
{
public:
    static const int SampleRate = 48000;
    static const int FrameSamples = 960;

    // The number and the frame
    static const int HeaderLength = 4;
    static const int MaxPacketLength = 240;

    // Speech sounds right from about 24 kbit/s on; more is spent on nothing a listener hears
    static const int Bitrate = 32000;

    // A share of the bits repeats the frame before, coarsely: the host mends a frame that
    // was lost with it. The encoder does so when it is told that frames are lost
    static const int ExpectedLossPercent = 10;

    typedef std::function<void(const char* packet, int length)> Sink;

    MicEncoder();
    ~MicEncoder();

    // False: the encoder could not be made, nothing comes out
    bool isReady() const
    {
        return m_Encoder != nullptr;
    }

    // The sound stopped and will go on later: what is left of it is dropped and the encoder
    // starts anew. The numbers of the frames go on
    void restart();

    // Every frame that got full goes to the sink, in order
    void feed(const int16_t* samples, int count, const Sink& sink);

    // The number the next frame gets
    uint32_t nextFrame() const
    {
        return m_NextFrame;
    }

    // The frames given to the sink so far
    uint64_t framesMade() const
    {
        return m_FramesMade;
    }

private:
    MicEncoder(const MicEncoder&) = delete;
    MicEncoder& operator=(const MicEncoder&) = delete;

    void encode(const int16_t* frame, const Sink& sink);

    OpusEncoder* m_Encoder;
    int16_t m_Pending[FrameSamples];
    int m_PendingCount;
    uint32_t m_NextFrame;
    uint64_t m_FramesMade;
};

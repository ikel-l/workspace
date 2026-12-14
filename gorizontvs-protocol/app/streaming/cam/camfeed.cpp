#include "camfeed.h"

#include "camconvert.h"

void CamFeed::start(const CamLimits& limits)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    m_Limits = limits;
    m_Refused = 0;
    m_Mailbox.reset();
    m_Running = true;
}

void CamFeed::stop()
{
    // Whoever makes a picture now has the lock: it is waited for
    std::lock_guard<std::mutex> lock(m_Mutex);
    m_Running = false;
    m_Mailbox.close();
}

bool CamFeed::usable(int width, int height) const
{
    return m_Running && width >= 16 && height >= 16 && width <= 8192 && height <= 8192;
}

void CamFeed::nv12(const uint8_t* luma, int lumaStride, const uint8_t* chroma, int chromaStride,
                   int width, int height, bool fullRange, uint32_t timestampMs)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (!m_Running) {
        return;
    }
    if (!usable(width, height) || luma == nullptr || chroma == nullptr || lumaStride < width || chromaStride < (width & ~1)) {
        m_Refused++;
        return;
    }
    CamConvert::fromNv12(luma, lumaStride, chroma, chromaStride, width, height, fullRange, &m_Large);
    deliver(timestampMs);
}

void CamFeed::yuyv(const uint8_t* data, int stride, int width, int height, uint32_t timestampMs)
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (!m_Running) {
        return;
    }
    if (!usable(width, height) || data == nullptr || stride < 2 * (width & ~1)) {
        m_Refused++;
        return;
    }
    CamConvert::fromYuyv(data, stride, width, height, &m_Large);
    deliver(timestampMs);
}

void CamFeed::deliver(uint32_t timestampMs)
{
    if (m_Large.width > m_Limits.width || m_Large.height > m_Limits.height) {
        CamConvert::fit(m_Large, m_Limits.width, m_Limits.height, &m_Ready);
        m_Ready.timestampMs = timestampMs;
        m_Mailbox.put(&m_Ready);
    } else {
        m_Large.timestampMs = timestampMs;
        m_Mailbox.put(&m_Large);
    }
}

void CamFeed::fail()
{
    m_Mailbox.fail();
}

int CamFeed::take(CamFrame* frame, int timeoutMs)
{
    return m_Mailbox.take(frame, timeoutMs);
}

int CamFeed::dropped()
{
    return m_Mailbox.dropped();
}

int CamFeed::refused()
{
    std::lock_guard<std::mutex> lock(m_Mutex);
    return m_Refused;
}

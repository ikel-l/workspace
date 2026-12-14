#pragma once

#include "camframe.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <utility>

// Where the system puts the pictures of a camera and the camera of this program takes them.
// Windows and macOS give the pictures on a thread of their own, whenever one is ready; the
// one who sends them asks for the next when it can take it.
//
// One picture is kept, the newest: what was not taken in time is of no use any more.
// Any thread.
class CamMailbox
{
public:
    // A picture of the camera: the frame is taken away from the caller and what was kept
    // before is given back in it, so that no memory is asked for with every picture
    void put(CamFrame* frame)
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (m_Closed) {
                return;
            }
            std::swap(m_Frame, *frame);
            if (m_Full) {
                m_Dropped++;
            }
            m_Full = true;
        }
        m_Changed.notify_one();
    }

    // The camera is gone: whoever waits is told, and so is everyone who asks afterwards
    void fail()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Failed = true;
        }
        m_Changed.notify_all();
    }

    // Nothing is taken in any more, and nothing is kept
    void close()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Closed = true;
            m_Full = false;
        }
        m_Changed.notify_all();
    }

    // As it was made: for the next camera
    void reset()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Closed = false;
        m_Failed = false;
        m_Full = false;
        m_Dropped = 0;
    }

    // Waits for a picture, for so many milliseconds at most. 1: it is in the frame. 0: none
    // came in that time. -1: the camera is gone. A picture that is there is given before it
    // is said that the camera is gone
    int take(CamFrame* frame, int timeoutMs)
    {
        std::unique_lock<std::mutex> lock(m_Mutex);
        auto ready = [this] {
            return m_Full || m_Failed || m_Closed;
        };
        if (!ready() && timeoutMs > 0) {
            m_Changed.wait_for(lock, std::chrono::milliseconds(timeoutMs), ready);
        }
        if (m_Full) {
            std::swap(m_Frame, *frame);
            m_Full = false;
            return 1;
        }
        return m_Failed || m_Closed ? -1 : 0;
    }

    // How many pictures were put on top of one that nobody had taken
    int dropped()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Dropped;
    }

private:
    std::mutex m_Mutex;
    std::condition_variable m_Changed;
    CamFrame m_Frame;
    bool m_Full = false;
    bool m_Failed = false;
    bool m_Closed = false;
    int m_Dropped = 0;
};

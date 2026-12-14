#pragma once

#include <QThread>

class FocusReporterWorker;

// Tells the GorizontVS client that started this program whether the stream window has the
// keyboard focus. The client keeps what the user copies while working with other programs
// away from the remote desktop, and only this program knows when its window is the one the
// user works with.
//
// Where to report comes with the environment: GORIZONTVS_FOCUS_CHANNEL=<port>:<token>, a TCP
// port on 127.0.0.1. The first line sent is "GVSFOCUS1 <token>", then "1" or "0", a line
// for every change. When this program ends, however it ends, the connection is closed, and
// the client takes that for a window without the focus.
//
// Without the variable nothing is started and report() does nothing.
class FocusReporter
{
public:
    FocusReporter();
    ~FocusReporter();

    bool isEnabled() const
    {
        return m_Worker != nullptr;
    }

    // From any thread. Returns at once: the stream never waits for the client
    void report(bool focused);

private:
    FocusReporter(const FocusReporter&) = delete;
    FocusReporter& operator=(const FocusReporter&) = delete;

    QThread m_Thread;
    FocusReporterWorker* m_Worker;
};

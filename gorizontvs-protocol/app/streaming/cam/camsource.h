#pragma once

#include "camframe.h"

#include <string>

// Where the pictures come from: a camera of this computer. The tests have their own.
//
// Used by one thread at a time.
class CamSource
{
public:
    virtual ~CamSource() = default;

    // Opens the camera for pictures that are not larger and not more frequent than the
    // limits say. False: there is no camera to take pictures from, the reason is in
    // the text. The frames in a second the camera gives are put into *fps
    virtual bool open(const CamLimits& limits, int* fps, std::string* error) = 0;

    // Waits for the next picture, for so many milliseconds at most. 1: the picture is in
    // the frame. 0: none came in that time. -1: the camera is gone
    virtual int read(CamFrame* frame, int timeoutMs) = 0;

    // The camera is free for the other programs after it. Nothing when it is not open
    virtual void close() = 0;

    // What the camera is, for the log
    virtual std::string description() const = 0;
};

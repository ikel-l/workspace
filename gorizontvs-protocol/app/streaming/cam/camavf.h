#pragma once

#include "cammode.h"
#include "camsource.h"

#include <string>

// A camera of macOS (AVFoundation). The camera the system takes for the usual one, or the
// one whose name has what GORIZONTVS_CAM_DEVICE says in it.
//
// Which of its pictures are taken: see CamModes. The system gives them as NV12 whatever the
// camera makes. The first time the system asks the user whether this program may have the
// camera (NSCameraUsageDescription of Info.plist is what it shows); without the consent
// there is no camera, and the log says where it is given.
class CamAvf : public CamSource
{
public:
    CamAvf();
    ~CamAvf() override;

    bool open(const CamLimits& limits, int* fps, std::string* error) override;
    int read(CamFrame* frame, int timeoutMs) override;
    void close() override;
    std::string description() const override;

private:
    CamAvf(const CamAvf&) = delete;
    CamAvf& operator=(const CamAvf&) = delete;

    struct Private;
    Private* m_Private;
    std::string m_Name;
    CamMode m_Mode;
};

#pragma once

#include "camfeed.h"
#include "cammode.h"
#include "camsource.h"

#include <memory>
#include <string>

// A camera of Windows (Media Foundation). The first camera the system names that gives
// pictures, or the one whose name has what GORIZONTVS_CAM_DEVICE says in it.
//
// Which of its pictures are taken: see CamModes. The system opens the JPEG pictures of the
// cameras itself and gives them as NV12 or YUY2. A camera that the privacy settings of
// Windows do not let the programs have gives none, and the log says so.
class CamWinMf : public CamSource
{
public:
    CamWinMf();
    ~CamWinMf() override;

    bool open(const CamLimits& limits, int* fps, std::string* error) override;
    int read(CamFrame* frame, int timeoutMs) override;
    void close() override;
    std::string description() const override;

    struct State;

private:
    CamWinMf(const CamWinMf&) = delete;
    CamWinMf& operator=(const CamWinMf&) = delete;

    struct Device;
    bool openDevice(Device& device, const CamLimits& limits, std::string* error);
    void release();

    std::shared_ptr<State> m_State;
    Device* m_Device;
    std::string m_Name;
    CamMode m_Mode;
    bool m_Com;
    bool m_Started;
};

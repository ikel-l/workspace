#include "camwinmf.h"

#include "camconvert.h"

#include <SDL.h>

#include <windows.h>

#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace {

const DWORD kVideoStream = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
const DWORD kAllStreams = (DWORD)MF_SOURCE_READER_ALL_STREAMS;

template <class T>
void drop(T*& object)
{
    if (object != nullptr) {
        object->Release();
        object = nullptr;
    }
}

std::string narrow(const wchar_t* text)
{
    if (text == nullptr) {
        return std::string();
    }
    int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) {
        return std::string();
    }
    std::string result((size_t)length - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, &result[0], length, nullptr, nullptr);
    return result;
}

std::string lower(std::string text)
{
    for (char& one : text) {
        if (one >= 'A' && one <= 'Z') {
            one = (char)(one - 'A' + 'a');
        }
    }
    return text;
}

std::string failure(const char* what, HRESULT hr)
{
    char code[32];
    snprintf(code, sizeof(code), "0x%08lX", (unsigned long)hr);
    std::string text = std::string(what) + ": " + code;
    if (hr == E_ACCESSDENIED) {
        text += " (the privacy settings of Windows do not let the programs have the camera: Settings, Privacy and security, Camera)";
    }
    return text;
}

// What the pictures are that the reader gives now
struct Format
{
    bool nv12 = false;
    int width = 0;
    int height = 0;
    int stride = 0;
    bool fullRange = false;
};

bool readFormat(IMFSourceReader* reader, Format* format)
{
    IMFMediaType* type = nullptr;
    if (FAILED(reader->GetCurrentMediaType(kVideoStream, &type))) {
        return false;
    }

    GUID subtype = GUID_NULL;
    UINT32 width = 0;
    UINT32 height = 0;
    bool known = SUCCEEDED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) &&
            SUCCEEDED(MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &width, &height)) &&
            (subtype == MFVideoFormat_NV12 || subtype == MFVideoFormat_YUY2) &&
            width >= 16 && height >= 16 && width <= 8192 && height <= 8192;
    if (known) {
        format->nv12 = subtype == MFVideoFormat_NV12;
        format->width = (int)width;
        format->height = (int)height;
        // The rows of a picture in memory may be longer than the picture is wide
        INT32 stride = (INT32)MFGetAttributeUINT32(type, MF_MT_DEFAULT_STRIDE, 0);
        int least = format->nv12 ? format->width : 2 * format->width;
        format->stride = stride >= least ? stride : least;
        format->fullRange = MFGetAttributeUINT32(type, MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_Unknown) == MFNominalRange_0_255;
    }
    type->Release();
    return known;
}

}

// What the camera and the thread the system gives the pictures on have together
struct CamWinMf::State
{
    std::mutex mutex;
    // Not kept alive by this: the camera has it, and takes it away under the mutex
    IMFSourceReader* reader = nullptr;
    Format format;
    bool said = false;
    CamFeed feed;
};

namespace {

class Receiver : public IMFSourceReaderCallback
{
public:
    explicit Receiver(const std::shared_ptr<CamWinMf::State>& state)
        : m_References(1),
          m_State(state)
    {
    }

    virtual ~Receiver() = default;

    STDMETHODIMP QueryInterface(REFIID id, void** object) override
    {
        if (object == nullptr) {
            return E_POINTER;
        }
        if (id == IID_IUnknown || id == IID_IMFSourceReaderCallback) {
            *object = static_cast<IMFSourceReaderCallback*>(this);
            AddRef();
            return S_OK;
        }
        *object = nullptr;
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override
    {
        return (ULONG)++m_References;
    }

    STDMETHODIMP_(ULONG) Release() override
    {
        long left = --m_References;
        if (left == 0) {
            delete this;
        }
        return (ULONG)left;
    }

    STDMETHODIMP OnReadSample(HRESULT status, DWORD, DWORD flags, LONGLONG, IMFSample* sample) override
    {
        CamWinMf::State& state = *m_State;
        std::lock_guard<std::mutex> lock(state.mutex);
        if (state.reader == nullptr) {
            // The camera is being closed
            return S_OK;
        }

        if (FAILED(status) || (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM)) != 0) {
            if (!state.said) {
                state.said = true;
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Camera: Windows gives no more pictures: %s",
                             failure("the reader", FAILED(status) ? status : MF_E_END_OF_STREAM).c_str());
            }
            state.feed.fail();
            return S_OK;
        }

        if ((flags & (MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED | MF_SOURCE_READERF_NATIVEMEDIATYPECHANGED)) != 0) {
            if (!readFormat(state.reader, &state.format)) {
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                             "Camera: the camera gives pictures of a kind this program does not read now");
                state.feed.fail();
                return S_OK;
            }
        }

        if (sample != nullptr) {
            take(state, sample);
        }

        // The next one
        HRESULT hr = state.reader->ReadSample(kVideoStream, 0, nullptr, nullptr, nullptr, nullptr);
        if (FAILED(hr)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Camera: %s", failure("the next picture cannot be asked for", hr).c_str());
            state.feed.fail();
        }
        return S_OK;
    }

    STDMETHODIMP OnFlush(DWORD) override
    {
        return S_OK;
    }

    STDMETHODIMP OnEvent(DWORD, IMFMediaEvent*) override
    {
        return S_OK;
    }

private:
    static void take(CamWinMf::State& state, IMFSample* sample)
    {
        const Format& format = state.format;
        uint32_t now = SDL_GetTicks();

        IMFMediaBuffer* buffer = nullptr;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer)) || buffer == nullptr) {
            return;
        }

        // With the rows as they are in memory, when the buffer says how long they are
        IMF2DBuffer* plane = nullptr;
        BYTE* first = nullptr;
        LONG pitch = 0;
        if (SUCCEEDED(buffer->QueryInterface(IID_IMF2DBuffer, (void**)&plane)) && plane != nullptr) {
            if (SUCCEEDED(plane->Lock2D(&first, &pitch))) {
                if (first != nullptr && pitch > 0) {
                    if (format.nv12) {
                        state.feed.nv12(first, (int)pitch, first + (size_t)pitch * format.height, (int)pitch,
                                        format.width, format.height, format.fullRange, now);
                    } else {
                        state.feed.yuyv(first, (int)pitch, format.width, format.height, now);
                    }
                }
                plane->Unlock2D();
                plane->Release();
                buffer->Release();
                return;
            }
            plane->Release();
        }

        BYTE* data = nullptr;
        DWORD length = 0;
        if (SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
            if (data != nullptr) {
                if (format.nv12) {
                    int rows = CamConvert::nv12Rows((size_t)length, format.stride, format.height);
                    if (rows > 0) {
                        state.feed.nv12(data, format.stride, data + (size_t)format.stride * rows, format.stride,
                                        format.width, format.height, format.fullRange, now);
                    }
                } else if ((size_t)length >= (size_t)format.stride * format.height) {
                    state.feed.yuyv(data, format.stride, format.width, format.height, now);
                }
            }
            buffer->Unlock();
        }
        buffer->Release();
    }

    std::atomic<long> m_References;
    std::shared_ptr<CamWinMf::State> m_State;
};

}

// A camera the system names
struct CamWinMf::Device
{
    IMFMediaSource* source = nullptr;
    IMFSourceReader* reader = nullptr;
    IMFSourceReaderCallback* receiver = nullptr;
};

CamWinMf::CamWinMf()
    : m_State(std::make_shared<State>()),
      m_Device(new Device()),
      m_Com(false),
      m_Started(false)
{
}

CamWinMf::~CamWinMf()
{
    close();
    delete m_Device;
}

bool CamWinMf::open(const CamLimits& limits, int* fps, std::string* error)
{
    close();

    // Whatever the thread is that asks: the camera is used from it until it is closed
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    m_Com = SUCCEEDED(hr);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        *error = failure("CoInitializeEx", hr);
        return false;
    }
    hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(hr)) {
        *error = failure("Media Foundation cannot be started (it is not a part of the N editions of Windows without the Media Feature Pack)", hr);
        release();
        return false;
    }
    m_Started = true;

    // The cameras there are
    IMFAttributes* wanted = nullptr;
    IMFActivate** found = nullptr;
    UINT32 count = 0;
    hr = MFCreateAttributes(&wanted, 1);
    if (SUCCEEDED(hr)) {
        hr = wanted->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
    }
    if (SUCCEEDED(hr)) {
        hr = MFEnumDeviceSources(wanted, &found, &count);
    }
    drop(wanted);
    if (FAILED(hr)) {
        *error = failure("the cameras cannot be listed", hr);
        release();
        return false;
    }

    const char* named = getenv("GORIZONTVS_CAM_DEVICE");
    std::string part = named != nullptr ? lower(named) : std::string();
    std::string why = count == 0 ? "this computer has no camera" :
                                   "no camera has '" + part + "' in its name (GORIZONTVS_CAM_DEVICE)";
    bool opened = false;
    for (UINT32 i = 0; i < count; i++) {
        if (!opened) {
            WCHAR* text = nullptr;
            UINT32 length = 0;
            std::string name;
            if (SUCCEEDED(found[i]->GetAllocatedString(MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &text, &length))) {
                name = narrow(text);
                CoTaskMemFree(text);
            }
            if (part.empty() || lower(name).find(part) != std::string::npos) {
                std::string reason;
                hr = found[i]->ActivateObject(IID_IMFMediaSource, (void**)&m_Device->source);
                if (FAILED(hr)) {
                    reason = failure("the camera cannot be taken", hr);
                } else if (openDevice(*m_Device, limits, &reason)) {
                    m_Name = name;
                    opened = true;
                }
                if (!opened) {
                    why = (name.empty() ? std::string("a camera") : name) + ": " + reason;
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Camera: passed over: %s", why.c_str());
                    {
                        std::lock_guard<std::mutex> lock(m_State->mutex);
                        m_State->reader = nullptr;
                    }
                    drop(m_Device->reader);
                    drop(m_Device->receiver);
                    if (m_Device->source != nullptr) {
                        m_Device->source->Shutdown();
                    }
                    drop(m_Device->source);
                }
            }
        }
        found[i]->Release();
    }
    CoTaskMemFree(found);

    if (!opened) {
        *error = why;
        release();
        return false;
    }
    *fps = CamModes::wantedFps(m_Mode, limits);
    return true;
}

bool CamWinMf::openDevice(Device& device, const CamLimits& limits, std::string* error)
{
    State& state = *m_State;

    device.receiver = new Receiver(m_State);
    IMFAttributes* attributes = nullptr;
    HRESULT hr = MFCreateAttributes(&attributes, 2);
    if (SUCCEEDED(hr)) {
        hr = attributes->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK, device.receiver);
    }
    if (SUCCEEDED(hr)) {
        // The system opens the JPEG pictures and makes NV12 of whatever the camera gives
        hr = attributes->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
    }
    if (SUCCEEDED(hr)) {
        hr = MFCreateSourceReaderFromMediaSource(device.source, attributes, &device.reader);
    }
    drop(attributes);
    if (FAILED(hr)) {
        *error = failure("the camera cannot be read", hr);
        return false;
    }
    IMFSourceReader* reader = device.reader;

    // What the camera can give
    std::vector<CamMode> all;
    std::vector<bool> ready;
    for (DWORD index = 0; index < 4096; index++) {
        IMFMediaType* type = nullptr;
        hr = reader->GetNativeMediaType(kVideoStream, index, &type);
        if (FAILED(hr)) {
            break;
        }
        GUID subtype = GUID_NULL;
        UINT32 width = 0;
        UINT32 height = 0;
        UINT32 numerator = 0;
        UINT32 denominator = 0;
        if (SUCCEEDED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) &&
                SUCCEEDED(MFGetAttributeSize(type, MF_MT_FRAME_SIZE, &width, &height)) &&
                SUCCEEDED(MFGetAttributeRatio(type, MF_MT_FRAME_RATE, &numerator, &denominator)) &&
                denominator != 0 && width <= 8192 && height <= 8192) {
            CamMode mode;
            mode.width = (int)width;
            mode.height = (int)height;
            mode.fps = (int)((numerator + denominator / 2) / denominator);
            mode.compressed = !(subtype == MFVideoFormat_NV12 || subtype == MFVideoFormat_YUY2);
            mode.index = (int)index;
            all.push_back(mode);
        }
        type->Release();
    }
    all = CamModes::sorted(all, limits);
    if (all.empty()) {
        *error = "the camera names no pictures it can give";
        return false;
    }

    // The best the camera and the system agree to
    std::string why;
    bool chosen = false;
    for (const CamMode& mode : all) {
        IMFMediaType* type = nullptr;
        hr = reader->GetNativeMediaType(kVideoStream, (DWORD)mode.index, &type);
        if (SUCCEEDED(hr)) {
            hr = reader->SetCurrentMediaType(kVideoStream, nullptr, type);
            type->Release();
        }
        if (FAILED(hr)) {
            why = failure("the camera does not take the picture it named", hr);
            if (hr == E_ACCESSDENIED) {
                break;
            }
            continue;
        }
        if (mode.compressed) {
            const GUID kinds[] = {MFVideoFormat_NV12, MFVideoFormat_YUY2};
            hr = E_FAIL;
            for (const GUID& kind : kinds) {
                IMFMediaType* made = nullptr;
                HRESULT one = MFCreateMediaType(&made);
                if (SUCCEEDED(one)) {
                    one = made->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
                }
                if (SUCCEEDED(one)) {
                    one = made->SetGUID(MF_MT_SUBTYPE, kind);
                }
                if (SUCCEEDED(one)) {
                    one = reader->SetCurrentMediaType(kVideoStream, nullptr, made);
                }
                drop(made);
                hr = one;
                if (SUCCEEDED(one)) {
                    break;
                }
            }
            if (FAILED(hr)) {
                why = failure("Windows does not open the pictures of the camera", hr);
                continue;
            }
        }
        Format format;
        if (!readFormat(reader, &format)) {
            why = "the camera gives pictures of a kind this program does not read";
            continue;
        }

        m_Mode = mode;
        m_Mode.width = format.width;
        m_Mode.height = format.height;
        {
            std::lock_guard<std::mutex> lock(state.mutex);
            state.format = format;
            state.said = false;
        }
        chosen = true;
        break;
    }
    if (!chosen) {
        *error = why;
        return false;
    }

    reader->SetStreamSelection(kAllStreams, FALSE);
    hr = reader->SetStreamSelection(kVideoStream, TRUE);
    if (FAILED(hr)) {
        *error = failure("the pictures of the camera cannot be chosen", hr);
        return false;
    }

    state.feed.start(limits);
    {
        std::lock_guard<std::mutex> lock(state.mutex);
        state.reader = reader;
    }
    hr = reader->ReadSample(kVideoStream, 0, nullptr, nullptr, nullptr, nullptr);
    if (FAILED(hr)) {
        state.feed.stop();
        *error = failure("the camera does not start", hr);
        return false;
    }
    return true;
}

int CamWinMf::read(CamFrame* frame, int timeoutMs)
{
    return m_State->feed.take(frame, timeoutMs);
}

void CamWinMf::close()
{
    release();
}

void CamWinMf::release()
{
    State& state = *m_State;
    state.feed.stop();
    {
        // After it the thread of the system does not touch the reader
        std::lock_guard<std::mutex> lock(state.mutex);
        state.reader = nullptr;
    }
    drop(m_Device->reader);
    drop(m_Device->receiver);
    if (m_Device->source != nullptr) {
        // The camera is free for the other programs with it
        m_Device->source->Shutdown();
    }
    drop(m_Device->source);

    if (m_Started) {
        MFShutdown();
        m_Started = false;
    }
    if (m_Com) {
        CoUninitialize();
        m_Com = false;
    }
}

std::string CamWinMf::description() const
{
    char text[96];
    snprintf(text, sizeof(text), ", %dx%d, %d frames in a second%s", m_Mode.width, m_Mode.height, m_Mode.fps,
             m_Mode.compressed ? ", JPEG" : "");
    return (m_Name.empty() ? std::string("a camera") : m_Name) + text;
}

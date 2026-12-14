#pragma once

class UsbManager;
class UsbOverlay;
class Camera;
class Microphone;
class SdlInputHandler;
struct SDL_Window;
union SDL_Event;

namespace Overlay {
class OverlayManager;
}

// USB devices of this computer in the virtual machine the stream comes from.
//
// The GorizontVS client that started this program opens tunnels to the USB redirection
// slots of the virtual machine and tells, with the environment, where they are and which
// devices may be redirected; see UsbSettings. This program finds the devices, takes them
// from the system and speaks usbredir with QEMU through the tunnels.
//
// Without the variable no device is redirected, and the panel over the stream is there for
// the buttons of the stream window alone: the full screen and the end of the stream. And
// for the microphone and the camera of this computer, when the broker allows them. In a build without USB
// redirection nothing is started and the functions do nothing.
class UsbRedirection
{
public:
    UsbRedirection();
    ~UsbRedirection();

    // Once the stream window is there. The microphone and the camera, when given, must have
    // been started and must live until stop()
    void start(SDL_Window* window,
               Overlay::OverlayManager* overlays,
               SdlInputHandler* input,
               int videoWidth, int videoHeight,
               Microphone* microphone = nullptr,
               Camera* camera = nullptr);

    // Every device goes back to this computer
    void stop();

    // Whether the user works with the stream window
    void setFocused(bool focused);

    // Every event of the stream window, before anybody else sees it. True: the event was
    // for the panel of the USB devices, see UsbOverlay, and must not go further
    bool handleEvent(SDL_Event* event);

    // What draws the stream was made anew, for a picture of this size
    void videoChanged(int videoWidth, int videoHeight);

    // With every turn of the loop of the events, see UsbOverlay::tick()
    void tick();

    // Nothing when not started
    UsbManager* manager() const
    {
        return m_Manager;
    }

private:
    UsbRedirection(const UsbRedirection&) = delete;
    UsbRedirection& operator=(const UsbRedirection&) = delete;

    UsbManager* m_Manager;
    UsbOverlay* m_Overlay;

    // The stream held the pointer when the panel was opened
    bool m_Captured;
};

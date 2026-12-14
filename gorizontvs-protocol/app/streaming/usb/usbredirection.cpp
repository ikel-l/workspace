#include "usbredirection.h"

#include <QtDebug>
#include <QtGlobal>

#ifdef HAVE_USBREDIR
#include "usbmanager.h"
#include "usboverlay.h"
#include "usbsettings.h"
#include "streaming/input/input.h"
#include "streaming/cam/camera.h"
#include "streaming/mic/microphone.h"
#endif

UsbRedirection::UsbRedirection()
    : m_Manager(nullptr),
      m_Overlay(nullptr),
      m_Captured(false)
{
}

UsbRedirection::~UsbRedirection()
{
    stop();
}

void UsbRedirection::start(SDL_Window* window,
                           Overlay::OverlayManager* overlays,
                           SdlInputHandler* input,
                           int videoWidth, int videoHeight,
                           Microphone* microphone, Camera* camera)
{
#ifdef HAVE_USBREDIR
    if (m_Overlay != nullptr) {
        return;
    }

    // Without the devices the panel is still there, for its buttons
    UsbSettings settings = UsbSettings::fromEnvironment();
    if (settings.isEnabled()) {
        m_Manager = new UsbManager(settings);
        if (!m_Manager->begin()) {
            delete m_Manager;
            m_Manager = nullptr;
        }
    }

    // The buttons do what the shortcuts of the stream window do
    UsbOverlay::Actions actions;
    if (input->canToggleFullScreen()) {
        actions.fullScreen = [input] {
            input->toggleFullScreen();
        };
    }
    actions.disconnect = [input] {
        input->quitStream();
    };

    // The row of the microphone does what Ctrl+Alt+Shift+A does. Without the word of the
    // broker there is no row
    if (microphone != nullptr && Microphone::isAllowed()) {
        actions.microphoneState = [microphone] {
            if (microphone->isOn()) {
                return UsbPanel::MicrophoneOn;
            }
            if (!microphone->isAvailable()) {
                return UsbPanel::MicrophoneRefused;
            }
            return microphone->hasDeviceFailed() ? UsbPanel::MicrophoneNoDevice : UsbPanel::MicrophoneOff;
        };
        actions.microphone = [microphone] {
            microphone->toggle();
        };
    }

    // And the row of the camera what Ctrl+Alt+Shift+W does
    if (camera != nullptr && Camera::isAllowed()) {
        actions.cameraState = [camera] {
            if (camera->isSending()) {
                return UsbPanel::CameraOn;
            }
            if (camera->isOn()) {
                return UsbPanel::CameraWaiting;
            }
            if (!camera->isAvailable()) {
                return UsbPanel::CameraRefused;
            }
            return camera->hasDeviceFailed() ? UsbPanel::CameraNoDevice : UsbPanel::CameraOff;
        };
        actions.camera = [camera] {
            camera->toggle();
        };
    }

    // While the panel is open the keys and the pointer are its own: the virtual machine
    // must not be left with a key that is down, and the pointer must be free to move
    m_Overlay = new UsbOverlay(m_Manager, window, overlays, videoWidth, videoHeight, [this, input](bool taken) {
        if (taken) {
            input->raiseAllKeys();
            m_Captured = input->isCaptureActive();
            if (m_Captured) {
                input->setCaptureActive(false);
            }
        }
        else if (m_Captured) {
            m_Captured = false;
            input->setCaptureActive(true);
        }
    }, actions);
#else
    Q_UNUSED(window);
    Q_UNUSED(overlays);
    Q_UNUSED(input);
    Q_UNUSED(videoWidth);
    Q_UNUSED(videoHeight);
    Q_UNUSED(microphone);
    Q_UNUSED(camera);
    if (!qEnvironmentVariableIsEmpty("GORIZONTVS_USB")) {
        qunsetenv("GORIZONTVS_USB");
        qWarning() << "USB: devices are not redirected, this build of the program cannot do it";
    }
#endif
}

void UsbRedirection::stop()
{
#ifdef HAVE_USBREDIR
    delete m_Overlay;
    m_Overlay = nullptr;

    if (m_Manager != nullptr) {
        m_Manager->end();
        delete m_Manager;
        m_Manager = nullptr;
    }
#endif
}

void UsbRedirection::setFocused(bool focused)
{
#ifdef HAVE_USBREDIR
    if (m_Manager != nullptr) {
        m_Manager->setFocused(focused);
    }
#else
    Q_UNUSED(focused);
#endif
}

bool UsbRedirection::handleEvent(SDL_Event* event)
{
#ifdef HAVE_USBREDIR
    return m_Overlay != nullptr && m_Overlay->handleEvent(event);
#else
    Q_UNUSED(event);
    return false;
#endif
}

void UsbRedirection::videoChanged(int videoWidth, int videoHeight)
{
#ifdef HAVE_USBREDIR
    if (m_Overlay != nullptr) {
        m_Overlay->videoChanged(videoWidth, videoHeight);
    }
#else
    Q_UNUSED(videoWidth);
    Q_UNUSED(videoHeight);
#endif
}

void UsbRedirection::tick()
{
#ifdef HAVE_USBREDIR
    if (m_Overlay != nullptr) {
        m_Overlay->tick();
    }
#endif
}

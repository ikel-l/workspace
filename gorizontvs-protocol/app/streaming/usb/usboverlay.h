#pragma once

#include "usbpanel.h"

#include <QSet>

#include <SDL.h>

#include <atomic>
#include <functional>
#include <memory>

// The devices have changed, or the window has: an SDL_USEREVENT with this code tells the
// panel so in the thread of the window. The stream has codes of its own for such events,
// SDL_CODE_FRAME_READY and SDL_CODE_FLUSH_WINDOW_EVENT_BARRIER; this one must differ
#define SDL_CODE_USB_CHANGED 200

class UsbManager;

namespace Overlay {
class OverlayManager;
}

// Puts the panel of the USB devices over the stream and gives it the keys and the pointer
// of the stream window.
//
// Lives in the thread that takes the events of the window. Every event goes through
// handleEvent() first; what the panel took must not reach the virtual machine.
//
// Ctrl+Alt+Shift+U opens and closes the panel. While it is open the virtual machine gets
// neither keys nor the pointer, the other shortcuts with Ctrl+Alt+Shift keep working.
//
// The panel shows the microphone of this computer too. It is switched with a shortcut as
// well, and may go off by itself; tick() is how the panel learns of that.
class UsbOverlay
{
public:
    // What the buttons of the panel do with the stream window: the same as its shortcuts
    struct Actions
    {
        // Takes the whole screen or gives it back. Nothing: the window cannot be changed,
        // and the panel has no such button
        std::function<void()> fullScreen;

        // Ends the stream
        std::function<void()> disconnect;

        // What the microphone of this computer is doing. Nothing: the broker does not
        // allow it, and the panel has no row for it
        std::function<UsbPanel::Microphone()> microphoneState;

        // Switches the microphone on, or off
        std::function<void()> microphone;

        // The same for the camera of this computer
        std::function<UsbPanel::Camera()> cameraState;
        std::function<void()> camera;
    };

    // What the stream is drawn in, and the size of its picture. The function is called
    // with true when the panel takes the keys and the pointer from the virtual machine,
    // with false when it gives them back.
    //
    // Without a manager the virtual machine takes no USB devices in this session, and the
    // panel is there for its buttons alone
    UsbOverlay(UsbManager* manager,
               SDL_Window* window,
               Overlay::OverlayManager* overlays,
               int videoWidth, int videoHeight,
               const std::function<void(bool)>& grab,
               const Actions& actions = Actions());
    ~UsbOverlay();

    // True: the event was for the panel, nobody else may see it
    bool handleEvent(SDL_Event* event);

    // What draws the stream was made anew
    void videoChanged(int videoWidth, int videoHeight);

    // With every turn of the loop of the events: what the panel shows of the window and of
    // the microphone may have been changed by somebody else. Draws only when it has
    void tick();

    const UsbPanel& panel() const
    {
        return m_Panel;
    }

    // Where a place of the panel is in the window, for the tests
    QPointF toWindow(const QPointF& at) const;

private:
    UsbOverlay(const UsbOverlay&) = delete;
    UsbOverlay& operator=(const UsbOverlay&) = delete;

    static void pushEvent();

    void measure();
    void refresh();
    void present(bool always);
    void follow();
    void look();
    void apply(const UsbPanel::Wish& wish);
    QPointF toPanel(int x, int y) const;

    bool handleKey(SDL_KeyboardEvent* event);
    bool handleMotion(SDL_MouseMotionEvent* event);
    bool handleButton(SDL_MouseButtonEvent* event);
    bool handleWheel(SDL_MouseWheelEvent* event);
    bool handleFinger(SDL_TouchFingerEvent* event);

    UsbManager* m_Manager;
    SDL_Window* m_Window;
    Overlay::OverlayManager* m_Overlays;
    std::function<void(bool)> m_Grab;
    Actions m_Actions;
    UsbPanel m_Panel;

    int m_VideoWidth;
    int m_VideoHeight;

    // Where the panel is. The middle of its top edge in the window, how many points of the
    // window a unit of the panel is, how many pixels of the picture a unit is, and the
    // largest picture that can be shown
    QPointF m_Origin;
    qreal m_Unit;
    qreal m_Scale;
    QSize m_Most;
    bool m_Measured;
    QSize m_ToldMost;
    bool m_ToldOnFrame;
    bool m_Missing;
    bool m_Shown;

    bool m_Open;

    // The keys that are down: those the panel took, and those it let through while open
    QSet<int> m_Keys;
    QSet<int> m_Passed;
    Uint32 m_Buttons;
    bool m_Touch;

    // Set by the thread of the manager, with an event on its way to this thread
    std::shared_ptr<std::atomic<bool>> m_Pending;
};

#include "usboverlay.h"

#include "usbmanager.h"
#include "streaming/streamutils.h"
#include "streaming/video/overlaymanager.h"
#include <QtDebug>
#include <QImage>

#include <cmath>
#include <cstring>

void UsbOverlay::pushEvent()
{
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_USEREVENT;
    event.user.code = SDL_CODE_USB_CHANGED;
    SDL_PushEvent(&event);
}

UsbOverlay::UsbOverlay(UsbManager* manager,
                       SDL_Window* window,
                       Overlay::OverlayManager* overlays,
                       int videoWidth, int videoHeight,
                       const std::function<void(bool)>& grab,
                       const Actions& actions)
    : m_Manager(manager),
      m_Window(window),
      m_Overlays(overlays),
      m_Grab(grab),
      m_Actions(actions),
      m_VideoWidth(videoWidth),
      m_VideoHeight(videoHeight),
      m_Unit(1),
      m_Scale(1),
      m_Measured(false),
      m_ToldOnFrame(false),
      m_Missing(false),
      m_Shown(false),
      m_Open(false),
      m_Buttons(0),
      m_Touch(false),
      m_Pending(std::make_shared<std::atomic<bool>>(false))
{
    // The manager may call it once more after it is told to stop: nothing of this object
    // is touched there
    if (m_Manager != nullptr) {
        std::shared_ptr<std::atomic<bool>> pending = m_Pending;
        m_Manager->setListener([pending] {
            if (!pending->exchange(true)) {
                pushEvent();
            }
        });
        qInfo() << "USB: the panel is ready, Ctrl+Alt+Shift+U opens it";
    }
    else {
        m_Panel.setUsbOffered(false);
        qInfo() << "USB: the panel is ready without the devices, it has the buttons of the stream window alone;"
                << "Ctrl+Alt+Shift+U opens it";
    }

    refresh();
}

UsbOverlay::~UsbOverlay()
{
    if (m_Manager != nullptr) {
        m_Manager->setListener(nullptr);
    }
    m_Overlays->setOverlayState(Overlay::OverlayUsb, false);
}

void UsbOverlay::measure()
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(m_Window, &width, &height);
    width = qMax(1, width);
    height = qMax(1, height);

    if (m_Overlays->overlaysFollowVideo() && m_VideoWidth > 0 && m_VideoHeight > 0) {
        // The picture is put on the frame of the stream and stretched to the window
        // together with the frame
        SDL_Rect src = {0, 0, m_VideoWidth, m_VideoHeight};
        SDL_Rect dst = {0, 0, width, height};
        StreamUtils::scaleSourceToDestinationSurface(&src, &dst);

        qreal stretch = (qreal)qMax(1, dst.w) / m_VideoWidth;
        m_Scale = qBound(0.5, 1 / stretch, 4.0);
        m_Unit = m_Scale * stretch;
        m_Origin = QPointF(dst.x + dst.w / 2.0, dst.y);
        m_Most = QSize(m_VideoWidth, m_VideoHeight);
        m_Panel.setRoom(QSizeF(dst.w / m_Unit, dst.h / m_Unit));
    }
    else {
        // A point of the window may be more than a pixel
        int pixelWidth = width;
        int pixelHeight = height;
#if SDL_VERSION_ATLEAST(2, 26, 0)
        SDL_GetWindowSizeInPixels(m_Window, &pixelWidth, &pixelHeight);
#else
        if (SDL_GetWindowFlags(m_Window) & SDL_WINDOW_OPENGL) {
            SDL_GL_GetDrawableSize(m_Window, &pixelWidth, &pixelHeight);
        }
#endif
        if (pixelWidth < 1 || pixelHeight < 1) {
            pixelWidth = width;
            pixelHeight = height;
        }

        m_Scale = qBound(0.5, (qreal)pixelWidth / width, 4.0);
        m_Unit = 1;
        m_Origin = QPointF(width / 2.0, 0);
        m_Most = QSize(pixelWidth, pixelHeight);
        m_Panel.setRoom(QSizeF(width, height));
    }

    m_Measured = true;

    // Once for each size: where the picture goes tells what draws the stream
    bool onFrame = m_Overlays->overlaysFollowVideo() && m_VideoWidth > 0 && m_VideoHeight > 0;
    if (m_Most != m_ToldMost || onFrame != m_ToldOnFrame) {
        m_ToldMost = m_Most;
        m_ToldOnFrame = onFrame;
        qInfo().nospace() << "USB: the panel is drawn on " << (onFrame ? "the frame of the stream" : "the window")
                          << ", " << m_Most.width() << "x" << m_Most.height() << " pixels, scale " << m_Scale;
    }
}

QPointF UsbOverlay::toPanel(int x, int y) const
{
    return QPointF((x - m_Origin.x()) / m_Unit, (y - m_Origin.y()) / m_Unit);
}

QPointF UsbOverlay::toWindow(const QPointF& at) const
{
    return QPointF(m_Origin.x() + at.x() * m_Unit, m_Origin.y() + at.y() * m_Unit);
}

void UsbOverlay::refresh()
{
    if (m_Manager != nullptr) {
        m_Panel.setDevices(m_Manager->devices(), m_Manager->slotCount());
    }
    present(false);
}

void UsbOverlay::look()
{
    // The window may have been changed by the shortcut, or by the system
    bool fullScreen = (SDL_GetWindowFlags(m_Window) & SDL_WINDOW_FULLSCREEN) != 0;
    m_Panel.setFullScreen(fullScreen, (bool)m_Actions.fullScreen);

    // And the microphone by its shortcut, or by the device that is gone
    UsbPanel::Microphone before = m_Panel.microphone();
    UsbPanel::Microphone now = m_Actions.microphoneState ? m_Actions.microphoneState() : UsbPanel::MicrophoneAbsent;
    m_Panel.setMicrophone(now);
    if (now != before) {
        static const char* const kNames[] = {"not allowed by the broker", "off", "on",
                                             "not taken by the virtual machine", "off, no device on this computer"};
        qInfo() << "USB: the panel, the microphone:" << kNames[now];
    }

    // And the camera, by its shortcut too, or by what the virtual machine does with it
    UsbPanel::Camera cameraBefore = m_Panel.camera();
    UsbPanel::Camera cameraNow = m_Actions.cameraState ? m_Actions.cameraState() : UsbPanel::CameraAbsent;
    m_Panel.setCamera(cameraNow);
    if (cameraNow != cameraBefore) {
        static const char* const kNames[] = {"not allowed by the broker", "off", "on, nobody takes the picture",
                                             "on, the picture is sent", "not taken by the virtual machine",
                                             "off, no camera on this computer"};
        qInfo() << "USB: the panel, the camera:" << kNames[cameraNow];
    }
}

void UsbOverlay::tick()
{
    present(false);
}

void UsbOverlay::present(bool always)
{
    if (!m_Measured) {
        measure();
        always = true;
    }

    // Before it is drawn: whoever closed the panel
    follow();
    look();

    if (!m_Panel.takeChanged() && !always) {
        return;
    }

    QImage picture = m_Panel.render(m_Scale);
    SDL_Surface* surface = nullptr;

    // A picture that is larger than what it is put on is not shown at all
    if (picture.width() <= m_Most.width() && picture.height() <= m_Most.height()) {
        surface = SDL_CreateRGBSurfaceWithFormat(0, picture.width(), picture.height(), 32,
                                                 SDL_PIXELFORMAT_ARGB8888);
    }
    if (surface == nullptr) {
        if (!m_Missing) {
            m_Missing = true;
            qWarning().nospace() << "USB: the panel is not shown, its picture of " << picture.width() << "x" << picture.height()
                                 << " pixels does not fit into " << m_Most.width() << "x" << m_Most.height();
        }
        if (m_Shown) {
            m_Shown = false;
            m_Overlays->setOverlayState(Overlay::OverlayUsb, false);
        }
        return;
    }

    for (int y = 0; y < picture.height(); y++) {
        memcpy((Uint8*)surface->pixels + (size_t)y * surface->pitch,
               picture.constScanLine(y),
               (size_t)picture.width() * 4);
    }
    m_Missing = false;
    m_Overlays->updateOverlayPicture(Overlay::OverlayUsb, surface);
    if (!m_Shown) {
        m_Shown = true;
        m_Overlays->setOverlayState(Overlay::OverlayUsb, true);
    }
}

void UsbOverlay::follow()
{
    if (m_Panel.isOpen() != m_Open) {
        m_Open = m_Panel.isOpen();
        qInfo() << "USB: the panel is" << (m_Open ? "open" : "closed");
        m_Grab(m_Open);
    }
}

void UsbOverlay::apply(const UsbPanel::Wish& wish)
{
    switch (wish.kind) {
    case UsbPanel::Wish::Nothing:
        break;

    case UsbPanel::Wish::Attach:
        if (m_Manager != nullptr) {
            m_Manager->attach(wish.id);
        }
        break;

    case UsbPanel::Wish::Detach:
        if (m_Manager != nullptr) {
            m_Manager->detach(wish.id);
        }
        break;

    case UsbPanel::Wish::Microphone:
        // The panel stays open: the user sees what came of it
        qInfo() << "USB: the panel, the switch of the microphone";
        if (m_Actions.microphone) {
            m_Actions.microphone();
        }
        break;

    case UsbPanel::Wish::Camera:
        // As the microphone
        qInfo() << "USB: the panel, the switch of the camera";
        if (m_Actions.camera) {
            m_Actions.camera();
        }
        break;

    case UsbPanel::Wish::FullScreen:
    case UsbPanel::Wish::Disconnect:
        // What the panel was opened for is done. The keys and the pointer go back to the
        // stream first: the window is about to change, or to go
        m_Panel.setOpen(false);
        present(false);

        if (wish.kind == UsbPanel::Wish::FullScreen) {
            qInfo() << "USB: the panel, the button of the full screen: the stream window"
                    << (m_Panel.isFullScreen() ? "leaves it" : "takes it");
            if (m_Actions.fullScreen) {
                m_Actions.fullScreen();
            }
        }
        else {
            qInfo() << "USB: the panel, the button that ends the stream";
            if (m_Actions.disconnect) {
                m_Actions.disconnect();
            }
        }
        break;
    }
}

void UsbOverlay::videoChanged(int videoWidth, int videoHeight)
{
    m_VideoWidth = videoWidth;
    m_VideoHeight = videoHeight;
    m_Measured = false;

    // What draws the stream now has not seen the picture
    present(true);
}

bool UsbOverlay::handleEvent(SDL_Event* event)
{
    if (event->type == SDL_USEREVENT) {
        // The stream tells itself of a frame and of the window with such events too
        if (event->user.code != SDL_CODE_USB_CHANGED) {
            return false;
        }
        m_Pending->store(false);
        refresh();
        return true;
    }

    switch (event->type) {
    case SDL_WINDOWEVENT:
        switch (event->window.event) {
        case SDL_WINDOWEVENT_SIZE_CHANGED:
#if SDL_VERSION_ATLEAST(2, 0, 18)
        case SDL_WINDOWEVENT_DISPLAY_CHANGED:
#endif
            // Once the others have dealt with the event: what draws the stream learns the
            // size of the window from it too
            m_Measured = false;
            if (!m_Pending->exchange(true)) {
                pushEvent();
            }
            break;
        case SDL_WINDOWEVENT_LEAVE:
            m_Panel.pointerLeft();
            present(false);
            break;
        }
        return false;

    case SDL_KEYDOWN:
    case SDL_KEYUP:
        return handleKey(&event->key);
    case SDL_MOUSEMOTION:
        return handleMotion(&event->motion);
    case SDL_MOUSEBUTTONDOWN:
    case SDL_MOUSEBUTTONUP:
        return handleButton(&event->button);
    case SDL_MOUSEWHEEL:
        return handleWheel(&event->wheel);
    case SDL_FINGERDOWN:
    case SDL_FINGERMOTION:
    case SDL_FINGERUP:
        return handleFinger(&event->tfinger);
    }

    return false;
}

bool UsbOverlay::handleKey(SDL_KeyboardEvent* event)
{
    int scancode = event->keysym.scancode;

    if (event->state != SDL_PRESSED) {
        // What the virtual machine has not seen go down it does not see go up. The keys
        // that were down when the panel opened were raised for it then
        if (m_Keys.remove(scancode)) {
            return true;
        }
        if (m_Passed.remove(scancode)) {
            return false;
        }
        return m_Open;
    }

    bool combo = (event->keysym.mod & KMOD_CTRL) &&
            (event->keysym.mod & KMOD_ALT) &&
            (event->keysym.mod & KMOD_SHIFT);

    // By the letter, and by the place of the key when the layout has no such letter
    SDL_Keycode sym = event->keysym.sym;
    bool letter = (sym >= SDLK_a && sym <= SDLK_z);
    if (combo && (sym == SDLK_u || (scancode == SDL_SCANCODE_U && !letter))) {
        m_Keys.insert(scancode);
        if (!event->repeat) {
            m_Panel.setOpen(!m_Panel.isOpen());
            present(false);
        }
        return true;
    }

    if (!m_Open) {
        return false;
    }

    // The other shortcuts of the stream window
    if (combo && scancode != SDL_SCANCODE_LCTRL && scancode != SDL_SCANCODE_RCTRL &&
            scancode != SDL_SCANCODE_LALT && scancode != SDL_SCANCODE_RALT &&
            scancode != SDL_SCANCODE_LSHIFT && scancode != SDL_SCANCODE_RSHIFT) {
        m_Passed.insert(scancode);
        return false;
    }

    m_Keys.insert(scancode);

    UsbPanel::Key key = UsbPanel::KeyOther;
    switch (scancode) {
    case SDL_SCANCODE_UP:
        key = UsbPanel::KeyUp;
        break;
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_TAB:
        key = UsbPanel::KeyDown;
        break;
    case SDL_SCANCODE_LEFT:
        key = UsbPanel::KeyLeft;
        break;
    case SDL_SCANCODE_RIGHT:
        key = UsbPanel::KeyRight;
        break;
    case SDL_SCANCODE_HOME:
    case SDL_SCANCODE_PAGEUP:
        key = UsbPanel::KeyFirst;
        break;
    case SDL_SCANCODE_END:
    case SDL_SCANCODE_PAGEDOWN:
        key = UsbPanel::KeyLast;
        break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
    case SDL_SCANCODE_SPACE:
        // Held down, it would switch the device back and forth
        key = event->repeat ? UsbPanel::KeyOther : UsbPanel::KeySwitch;
        break;
    case SDL_SCANCODE_ESCAPE:
        key = UsbPanel::KeyClose;
        break;
    }

    UsbPanel::Wish wish;
    m_Panel.key(key, &wish);
    apply(wish);
    present(false);
    return true;
}

bool UsbOverlay::handleMotion(SDL_MouseMotionEvent* event)
{
    // The pointer is held by the stream: it is nowhere in the window
    if (SDL_GetRelativeMouseMode()) {
        return m_Open;
    }

    m_Panel.pointerMoved(toPanel(event->x, event->y));
    present(false);

    // Closed, the panel lets the virtual machine see the pointer over the grip too
    return m_Open;
}

bool UsbOverlay::handleButton(SDL_MouseButtonEvent* event)
{
    Uint32 mask = SDL_BUTTON(event->button);

    if (event->state != SDL_PRESSED) {
        if (m_Buttons & mask) {
            m_Buttons &= ~mask;
            return true;
        }
        return m_Open;
    }

    bool taken = m_Open;
    if (event->button == SDL_BUTTON_LEFT && !SDL_GetRelativeMouseMode()) {
        UsbPanel::Wish wish;
        taken = m_Panel.pressed(toPanel(event->x, event->y), &wish);
        apply(wish);
        present(false);
    }

    if (taken) {
        m_Buttons |= mask;
        if (event->which == SDL_TOUCH_MOUSEID) {
            m_Touch = true;
        }
    }
    return taken;
}

bool UsbOverlay::handleWheel(SDL_MouseWheelEvent* event)
{
    if (!m_Open) {
        return false;
    }

    int steps = event->y;
#if SDL_VERSION_ATLEAST(2, 0, 4)
    if (event->direction == SDL_MOUSEWHEEL_FLIPPED) {
        steps = -steps;
    }
#endif
    m_Panel.wheel(steps);
    present(false);
    return true;
}

bool UsbOverlay::handleFinger(SDL_TouchFingerEvent* event)
{
    // The panel is worked with the pointer that the window makes of the finger; the finger
    // itself must not reach the virtual machine then
    bool taken = m_Open || m_Touch;
    if (event->type == SDL_FINGERUP) {
        m_Touch = false;
    }
    return taken;
}

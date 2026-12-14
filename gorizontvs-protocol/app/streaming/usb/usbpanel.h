#pragma once

#include "usbmanager.h"

#include <QImage>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QStringList>

class QColor;
class QPainter;

// The panel of the USB devices that is drawn over the stream, at the top of the window in
// the middle: which devices this computer has, which of them are with the virtual machine,
// and a switch for every one of them. Under the devices, the microphone of this computer
// with a switch of its own, when the broker allows it, and two buttons for the stream
// window itself: the full screen and back, and the end of the stream.
//
// Closed, it is a small grip at the edge of the window that grows into a tab under the
// pointer; a click on the tab opens the panel. Open, it takes every key and every click.
// While the microphone is on, the grip and the tab have a red mark: the user sees that the
// virtual machine hears this computer without opening anything.
//
// Knows nothing about the window and the stream: gets the pointer and the keys, tells what
// the user wants, and draws itself into a picture. Lengths are in the units of the panel,
// one unit is a point of the window. A place is counted from the middle of the top edge of
// the window: x grows to the right and is negative on the left half, y grows downwards.
class UsbPanel
{
public:
    enum Language {
        English,
        Russian
    };

    enum Key {
        KeyUp,
        KeyDown,
        KeyLeft,
        KeyRight,
        KeyFirst,
        KeyLast,
        KeySwitch,
        KeyClose,
        KeyOther
    };

    // What the user wants
    struct Wish {
        enum Kind {
            Nothing,
            Attach,
            Detach,
            // The stream window takes the whole screen, or stops taking it
            FullScreen,
            // The stream ends
            Disconnect,
            // The microphone goes on, or off
            Microphone,
            // The camera goes on, or off
            Camera
        };

        Kind kind = Nothing;

        // UsbDevice::id(), of Attach and Detach
        QString id;
    };

    // What is under the devices: the rows of the microphone and of the camera, and the
    // buttons
    enum Button {
        NoButton,
        ButtonMicrophone,
        ButtonCamera,
        ButtonFullScreen,
        ButtonDisconnect
    };

    // The microphone of this computer in the virtual machine
    enum Microphone {
        // Not allowed by the broker: the panel has no row for it. A window that is too
        // low for the row has none either, whatever the microphone does
        MicrophoneAbsent,
        MicrophoneOff,
        MicrophoneOn,
        // The virtual machine does not take the sound: the row cannot be switched
        MicrophoneRefused,
        // Off, because this computer gave no device to take the sound from
        MicrophoneNoDevice
    };

    // The camera of this computer in the virtual machine
    enum Camera {
        // Not allowed by the broker: the panel has no row for it. A window that is too
        // low for the row has none either, whatever the camera does
        CameraAbsent,
        CameraOff,
        // Switched on, but no program of the virtual machine takes the picture: the camera
        // of this computer is not open
        CameraWaiting,
        // The picture is being sent
        CameraOn,
        // The virtual machine does not take the picture: the row cannot be switched
        CameraRefused,
        // Off, because this computer gave no camera to take the picture from
        CameraNoDevice
    };

    UsbPanel();

    void setLanguage(Language language);

    // How many devices the virtual machine takes at the same time
    void setDevices(const QList<UsbEntry>& devices, int slotCount);

    // False: the virtual machine takes no USB devices of this computer in this session.
    // The panel is then for the buttons alone
    void setUsbOffered(bool offered);

    // Whether the stream window takes the whole screen now, and whether that can be
    // changed: there is no button for it when it cannot
    void setFullScreen(bool fullScreen, bool canToggle);

    // What the row of the microphone shows
    void setMicrophone(Microphone microphone);

    // What the row of the camera shows
    void setCamera(Camera camera);

    // How much of the window the panel may cover
    void setRoom(const QSizeF& room);

    bool isOpen() const
    {
        return m_Open;
    }
    void setOpen(bool open);

    // False: the panel is closed and the pointer is not over it, the event is not for it
    bool pointerMoved(const QPointF& at);
    void pointerLeft();

    // The left button. False: the click is not for the panel
    bool pressed(const QPointF& at, Wish* wish);

    // Positive: away from the user
    void wheel(int steps);

    void key(Key key, Wish* wish);

    // Of the picture; its top edge is the top edge of the window, its middle is the middle
    // of the window
    QSizeF size() const;

    // The picture, scale pixels for a unit, with alpha that is not premultiplied
    QImage render(qreal scale) const;

    // True once after something changed that is seen in the picture
    bool takeChanged();

    // What a row tells about its device, for the tests too
    QString statusText(const UsbEntry& entry) const;

    // The places the user can click, for the tests too
    QRectF cardRect() const;
    QRectF rowRect(int index) const;
    QRectF closeRect() const;
    // Nothing when there is no such button. The rows of the microphone and of the camera
    // are buttons too
    QRectF buttonRect(Button button) const;
    QRectF gripRect() const;
    QRectF tabRect() const;

    int rowCount() const
    {
        return m_Entries.size();
    }
    int currentRow() const
    {
        return m_Current;
    }
    // The button picked with the keys or the pointer; no row is picked then
    Button currentButton() const
    {
        return m_Button;
    }
    bool isFullScreen() const
    {
        return m_FullScreen;
    }
    Microphone microphone() const
    {
        return m_Microphone;
    }
    // What the row of the microphone tells, for the tests too
    QString microphoneText() const;
    // Whether the closed panel has the mark of the microphone that is on, for the tests
    bool hasMicrophoneMark() const
    {
        return m_Microphone == MicrophoneOn;
    }
    Camera camera() const
    {
        return m_Camera;
    }
    // What the row of the camera tells, for the tests too
    QString cameraText() const;
    // Whether the closed panel has the mark of the camera that sends its picture, for the tests
    bool hasCameraMark() const
    {
        return m_Camera == CameraOn;
    }
    int firstRow() const
    {
        return m_First;
    }
    int shownRows() const;
    const UsbEntry& entry(int index) const
    {
        return m_Entries.at(index);
    }

private:
    enum Icon {
        IconPlug,
        IconDrive,
        IconKey,
        IconCamera,
        IconPrinter,
        IconSound,
        IconScreen,
        IconExpand,
        IconShrink,
        IconLeave,
        IconMicrophone
    };

    enum Text {
        TextTitle,
        TextUsed,
        TextIdle,
        TextStarting,
        TextAttached,
        TextDenied,
        TextMounted,
        TextSystem,
        TextNoSlot,
        TextAccess,
        TextCanceled,
        TextOpen,
        TextSlot,
        TextNoAnswer,
        TextClaim,
        TextRejected,
        TextLost,
        TextError,
        TextEmpty,
        TextHintMove,
        TextHintSwitch,
        TextHintClose,
        TextDriver,
        TextDiskUnknown,
        TextDiskBusy,
        TextUnmountFailed,
        TextUsbDk,
        TextWindowsArm,
        TextGuestSilent,
        TextFullScreen,
        TextWindowed,
        TextDisconnect,
        TextSession,
        TextNoUsb,
        TextMicrophone,
        TextMicrophoneOff,
        TextMicrophoneOn,
        TextMicrophoneRefused,
        TextMicrophoneNoDevice,
        TextCamera,
        TextCameraOff,
        TextCameraWaiting,
        TextCameraOn,
        TextCameraRefused,
        TextCameraNoDevice,
        TextCount
    };

    QString text(Text which) const;
    static Icon iconOf(const UsbDevice& device);

    int attachedCount() const;
    qreal cardWidth() const;
    qreal listHeight() const;
    qreal footerHeight() const;
    qreal microphoneHeight() const;
    // The row is there and can be switched
    bool microphoneTakes() const;
    void forgetMicrophone();
    qreal cameraHeight() const;
    bool cameraTakes() const;
    void forgetCamera();
    // Whether the row is there and can be switched; true for the buttons that are there
    bool buttonTakes(Button button) const;
    Button buttonAt(const QPointF& at) const;
    // The one that comes after the given one, or before it; NoButton when there is none
    Button nextButton(Button from, int step) const;
    static Wish::Kind wishOf(Button button);
    void setButton(Button button);
    void setCurrent(int index, bool show);
    void setFirst(int first);
    void touch();
    Wish wishFor(int index) const;

    void drawGrip(QPainter& painter) const;
    void drawTab(QPainter& painter) const;
    void drawCard(QPainter& painter) const;
    void drawRow(QPainter& painter, int index, const QRectF& rect) const;
    void drawIcon(QPainter& painter, Icon icon, const QPointF& center, const QColor& color) const;
    void drawSwitch(QPainter& painter, const QRectF& rect, const UsbEntry& entry) const;
    void drawButton(QPainter& painter, Button button) const;
    // The row of the microphone, or of the camera
    void drawMedia(QPainter& painter, Button button) const;
    // The switch itself. Faint: it is on its way. Dead: it cannot be switched
    void drawToggle(QPainter& painter, const QRectF& rect, bool on, bool faint, bool dead) const;
    // Moves the left end to where the hint ends. False when there is no room for the hint
    // up to the right end, nothing is drawn then
    bool drawHint(QPainter& painter, qreal* left, qreal y, const QStringList& keys, const QString& text,
                  qreal right) const;

    Language m_Language;
    QList<UsbEntry> m_Entries;
    int m_SlotCount;
    bool m_UsbOffered;
    bool m_FullScreen;
    bool m_CanToggle;
    Microphone m_Microphone;
    Camera m_Camera;
    QSizeF m_Room;

    bool m_Open;
    bool m_Hover;
    bool m_OverClose;
    int m_Current;
    int m_PointerRow;
    Button m_Button;
    Button m_PointerButton;
    int m_First;
    bool m_Changed;
};

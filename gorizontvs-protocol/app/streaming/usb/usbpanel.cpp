#include "usbpanel.h"

#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QStringList>

#include <cmath>
#include <mutex>

namespace {

// The colours of the dark theme of the GorizontVS client
const QColor kSurface(0x1e, 0x29, 0x3b);
const QColor kRaised(0x27, 0x34, 0x49);
const QColor kInk(0xf1, 0xf5, 0xf9);
const QColor kMuted(0x94, 0xa3, 0xb8);
const QColor kBorder(0x33, 0x41, 0x55);
const QColor kAccent(0x2f, 0xb2, 0xd6);
const QColor kAccentHover(0x5e, 0xc6, 0xe3);
const QColor kSuccess(0x34, 0xd3, 0x99);
const QColor kDanger(0xf8, 0x71, 0x71);
const QColor kWarning(0xfb, 0xbf, 0x24);
const QColor kDisabled(0x47, 0x55, 0x69);
const QColor kNavy(0x10, 0x38, 0x4e);

const qreal kRadius = 13;
const qreal kSmallRadius = 9;

// The card
const qreal kGap = 8;
const qreal kShadow = 18;
const qreal kWidth = 440;
const qreal kHeader = 60;
const qreal kRow = 56;
const qreal kListPad = 4;
const qreal kFooter = 34;
// The buttons of the stream window, under the devices
const qreal kActions = 56;
const qreal kButton = 36;
const qreal kButtonGap = 10;
// The row of the microphone, between the devices and the buttons
const qreal kMicrophone = kRow + kListPad;
const qreal kEmpty = 104;
const int kMostRows = 6;

// The grip and the tab: what is seen, and what takes the pointer around it
const QRectF kGripShape(-24, 0, 48, 5);
// The mark of the microphone that is on, next to the grip
const QRectF kGripMark(29, 0, 9, 5);
// The mark of the camera that sends its picture, on the other side of the grip
const QRectF kGripCameraMark(-38, 0, 9, 5);
const QRectF kGripRect(-38, 0, 76, 12);
const QSizeF kGripPicture(80, 10);
const QRectF kTabShape(-58, 0, 116, 28);
const QRectF kTabRect(-66, 0, 132, 34);
const QSizeF kTabPicture(148, 40);

// In the order of UsbPanel::Text
const char* const kTexts[2][45] = {
    {
        "USB devices",
        "In the virtual machine: %1 of %2",
        "On this computer",
        "Connecting…",
        "In the virtual machine",
        "Not allowed by the administrator",
        "Unmount it on this computer first",
        "Select to connect the drive",
        "No free slots: return another device",
        "No permission to open the device",
        "The permission request was cancelled",
        "The device is busy or cannot be opened",
        "No connection to the virtual machine",
        "The virtual machine does not answer",
        "USB interface capture failed (usbredir %1)",
        "Rejected by the virtual machine",
        "Unplugged or stopped answering",
        "The device could not be redirected",
        "No USB devices are connected",
        "select",
        "switch",
        "close",
        "macOS driver active; connect manually",
        "Cannot verify the USB disk layout",
        "Partition still open in macOS",
        "Could not unmount. Close files and retry",
        "Install the UsbDk driver to connect",
        "Windows on ARM cannot hand it over",
        "The virtual machine does not see the device",
        "Full screen",
        "Windowed mode",
        "Disconnect",
        "Session",
        "USB redirection is not available",
        "Microphone",
        "Off",
        "On: the virtual machine hears you",
        "The virtual machine does not take the sound",
        "The microphone of this computer is not available",
        "Camera",
        "Off",
        "On: waiting for a program of the virtual machine",
        "On: the virtual machine sees you",
        "The virtual machine does not take the picture",
        "The camera of this computer is not available",
    },
    {
        "USB-устройства",
        "В виртуальной машине: %1 из %2",
        "На этом компьютере",
        "Подключается…",
        "В виртуальной машине",
        "Запрещено администратором",
        "Сначала размонтируйте устройство",
        "Выберите диск для подключения",
        "Нет свободных слотов: верните другое",
        "Нет прав на доступ к устройству",
        "Запрос прав отменён",
        "Устройство занято или не открывается",
        "Нет связи с виртуальной машиной",
        "Виртуальная машина не отвечает",
        "Не удалось захватить USB-интерфейс (usbredir %1)",
        "Не принято виртуальной машиной",
        "Устройство отключено или не отвечает",
        "Не удалось пробросить устройство",
        "USB-устройства не подключены",
        "выбор",
        "переключить",
        "закрыть",
        "Драйвер macOS активен. Подключите вручную",
        "Не удалось проверить разметку USB-диска",
        "Раздел всё ещё открыт в macOS",
        "Не удалось освободить том. Закройте файлы и повторите",
        "Для подключения установите драйвер UsbDk",
        "Windows на ARM не отдаёт это устройство",
        "Виртуальная машина не видит устройство",
        "Полный экран",
        "Оконный режим",
        "Отключиться",
        "Сеанс",
        "Проброс USB недоступен",
        "Микрофон",
        "Выключен",
        "Включён: виртуальная машина вас слышит",
        "Виртуальная машина не принимает звук",
        "Микрофон этого компьютера недоступен",
        "Камера",
        "Выключена",
        "Включена: ждёт программу в виртуальной машине",
        "Включена: виртуальная машина вас видит",
        "Виртуальная машина не принимает изображение",
        "Камера этого компьютера недоступна",
    },
};

// The fonts of the GorizontVS client come with the program. Without them the panel is
// drawn with the font of the system
struct Families
{
    QString medium;
    QString bold;
};

const Families& families()
{
    static std::once_flag once;
    static Families found;

    std::call_once(once, [] {
        auto load = [](const QString& file) {
            int id = QFontDatabase::addApplicationFont(file);
            if (id < 0) {
                return QString();
            }
            QStringList names = QFontDatabase::applicationFontFamilies(id);
            return names.isEmpty() ? QString() : names.first();
        };
        found.medium = load(QStringLiteral(":/data/Montserrat-Medium.ttf"));
        found.bold = load(QStringLiteral(":/data/Montserrat-SemiBold.ttf"));
    });
    return found;
}

QFont fontOf(bool bold, qreal size)
{
    const Families& known = families();
    const QString& family = bold ? known.bold : known.medium;

    QFont font;
    if (!family.isEmpty()) {
        font.setFamily(family);
    }
    font.setWeight(bold ? QFont::DemiBold : QFont::Medium);
    font.setPixelSize(qMax(1, qRound(size)));
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setStyleStrategy(QFont::PreferAntialias);
    return font;
}

QColor faded(const QColor& color, qreal alpha)
{
    QColor result = color;
    result.setAlphaF(alpha);
    return result;
}

bool same(const UsbEntry& a, const UsbEntry& b)
{
    return a.device.id() == b.device.id() &&
            a.device.vendor == b.device.vendor &&
            a.device.product == b.device.product &&
            a.device.name == b.device.name &&
            a.state == b.state &&
            a.allowed == b.allowed &&
            a.reason == b.reason;
}

// The left end of the text of a row of the card
const qreal kTextLeft = 62;

// The switch of a row, from the right end of the row
const QSizeF kSwitch(40, 22);
const qreal kSwitchRight = 14;

// A key in the hint at the bottom of the card
const qreal kKeyHeight = 18;
const qreal kKeyPad = 6;

// The language the user reads the programs in
UsbPanel::Language systemLanguage()
{
    QLocale locale = QLocale::system();
    QStringList wanted = locale.uiLanguages();
    QString first = wanted.isEmpty() ? locale.name() : wanted.first();
    return first.startsWith(QLatin1String("ru"), Qt::CaseInsensitive) ? UsbPanel::Russian : UsbPanel::English;
}

}

UsbPanel::UsbPanel()
    : m_Language(systemLanguage()),
      m_SlotCount(0),
      m_UsbOffered(true),
      m_FullScreen(false),
      m_CanToggle(true),
      m_Microphone(MicrophoneAbsent),
      m_Camera(CameraAbsent),
      m_Room(1280, 720),
      m_Open(false),
      m_Hover(false),
      m_OverClose(false),
      m_Current(-1),
      m_PointerRow(-1),
      m_Button(NoButton),
      m_PointerButton(NoButton),
      m_First(0),
      m_Changed(true)
{
    // The first use loads the fonts: not when the user opens the panel
    families();
}

void UsbPanel::setLanguage(Language language)
{
    if (m_Language != language) {
        m_Language = language;
        touch();
    }
}

QString UsbPanel::text(Text which) const
{
    static_assert(sizeof(kTexts[0]) / sizeof(kTexts[0][0]) == TextCount, "a text is missing");
    return QString::fromUtf8(kTexts[m_Language == Russian ? 1 : 0][which]);
}

void UsbPanel::touch()
{
    m_Changed = true;
}

bool UsbPanel::takeChanged()
{
    bool changed = m_Changed;
    m_Changed = false;
    return changed;
}

void UsbPanel::setDevices(const QList<UsbEntry>& devices, int slotCount)
{
    bool differs = devices.size() != m_Entries.size() || slotCount != m_SlotCount;
    for (int i = 0; !differs && i < devices.size(); i++) {
        differs = !same(devices.at(i), m_Entries.at(i));
    }
    if (!differs) {
        return;
    }

    QString current = m_Current >= 0 ? m_Entries.at(m_Current).device.id() : QString();

    m_Entries = devices;
    m_SlotCount = slotCount;

    m_Current = -1;
    for (int i = 0; i < m_Entries.size(); i++) {
        if (m_Entries.at(i).allowed && m_Entries.at(i).device.id() == current) {
            m_Current = i;
            break;
        }
    }

    setFirst(m_First);
    if (m_Current >= 0) {
        setCurrent(m_Current, true);
    }
    touch();
}

void UsbPanel::setUsbOffered(bool offered)
{
    if (offered != m_UsbOffered) {
        m_UsbOffered = offered;
        m_Current = -1;
        m_PointerRow = -1;
        m_First = 0;
        forgetMicrophone();
        forgetCamera();
        touch();
    }
}

void UsbPanel::setFullScreen(bool fullScreen, bool canToggle)
{
    if (fullScreen == m_FullScreen && canToggle == m_CanToggle) {
        return;
    }
    m_FullScreen = fullScreen;
    m_CanToggle = canToggle;
    if (!canToggle) {
        if (m_PointerButton == ButtonFullScreen) {
            m_PointerButton = NoButton;
        }
        if (m_Button == ButtonFullScreen) {
            m_Button = NoButton;
        }
    }
    touch();
}

void UsbPanel::setMicrophone(Microphone microphone)
{
    if (microphone == m_Microphone) {
        return;
    }

    qreal had = microphoneHeight() + cameraHeight();
    m_Microphone = microphone;

    forgetMicrophone();
    forgetCamera();
    if (had != microphoneHeight() + cameraHeight()) {
        // The devices have less room, or more
        setFirst(m_First);
        if (m_Current >= 0) {
            setCurrent(m_Current, true);
        }
    }
    touch();
}

bool UsbPanel::microphoneTakes() const
{
    return microphoneHeight() > 0 && m_Microphone != MicrophoneRefused;
}

void UsbPanel::forgetMicrophone()
{
    // A row that cannot be switched, or is not there, is not picked
    if (!microphoneTakes()) {
        if (m_PointerButton == ButtonMicrophone) {
            m_PointerButton = NoButton;
        }
        if (m_Button == ButtonMicrophone) {
            m_Button = NoButton;
        }
    }
}

qreal UsbPanel::microphoneHeight() const
{
    if (m_Microphone == MicrophoneAbsent) {
        return 0;
    }
    // A low window gets the panel without the row: the shortcut of the microphone and the
    // mark of the closed panel are still there
    qreal least = m_UsbOffered ? kRow + 2 * kListPad : 0;
    return m_Room.height() >= kGap + kHeader + least + kMicrophone + kActions + kShadow + 6 ? kMicrophone : 0;
}

void UsbPanel::setCamera(Camera camera)
{
    if (camera == m_Camera) {
        return;
    }

    qreal had = cameraHeight();
    m_Camera = camera;

    forgetCamera();
    if (had != cameraHeight()) {
        // The devices have less room, or more
        setFirst(m_First);
        if (m_Current >= 0) {
            setCurrent(m_Current, true);
        }
    }
    touch();
}

bool UsbPanel::cameraTakes() const
{
    return cameraHeight() > 0 && m_Camera != CameraRefused;
}

void UsbPanel::forgetCamera()
{
    // As the row of the microphone
    if (!cameraTakes()) {
        if (m_PointerButton == ButtonCamera) {
            m_PointerButton = NoButton;
        }
        if (m_Button == ButtonCamera) {
            m_Button = NoButton;
        }
    }
}

qreal UsbPanel::cameraHeight() const
{
    if (m_Camera == CameraAbsent) {
        return 0;
    }
    // Right under the row of the microphone when there is one. A low window gets the
    // panel without the row of the camera first, and then without that of the microphone
    qreal above = microphoneHeight();
    qreal height = above > 0 ? kRow : kMicrophone;
    qreal least = m_UsbOffered ? kRow + 2 * kListPad : 0;
    return m_Room.height() >= kGap + kHeader + least + above + height + kActions + kShadow + 6 ? height : 0;
}

QString UsbPanel::cameraText() const
{
    switch (m_Camera) {
    case CameraAbsent:
        break;
    case CameraOff:
        return text(TextCameraOff);
    case CameraWaiting:
        return text(TextCameraWaiting);
    case CameraOn:
        return text(TextCameraOn);
    case CameraRefused:
        return text(TextCameraRefused);
    case CameraNoDevice:
        return text(TextCameraNoDevice);
    }
    return QString();
}

bool UsbPanel::buttonTakes(Button button) const
{
    switch (button) {
    case NoButton:
        break;
    case ButtonMicrophone:
        return microphoneTakes();
    case ButtonCamera:
        return cameraTakes();
    case ButtonFullScreen:
        return m_CanToggle;
    case ButtonDisconnect:
        return true;
    }
    return false;
}

QString UsbPanel::microphoneText() const
{
    switch (m_Microphone) {
    case MicrophoneAbsent:
        break;
    case MicrophoneOff:
        return text(TextMicrophoneOff);
    case MicrophoneOn:
        return text(TextMicrophoneOn);
    case MicrophoneRefused:
        return text(TextMicrophoneRefused);
    case MicrophoneNoDevice:
        return text(TextMicrophoneNoDevice);
    }
    return QString();
}

void UsbPanel::setRoom(const QSizeF& room)
{
    if (room == m_Room) {
        return;
    }
    m_Room = room;
    forgetMicrophone();
    forgetCamera();
    setFirst(m_First);
    if (m_Current >= 0) {
        setCurrent(m_Current, true);
    }
    touch();
}

void UsbPanel::setOpen(bool open)
{
    if (open == m_Open) {
        return;
    }
    m_Open = open;
    m_Hover = false;
    m_OverClose = false;
    m_PointerRow = -1;
    m_PointerButton = NoButton;
    m_Button = NoButton;
    if (!open) {
        m_Current = -1;
    }
    touch();
}

int UsbPanel::attachedCount() const
{
    int count = 0;
    for (const UsbEntry& entry : m_Entries) {
        if (entry.state == UsbEntry::Attached) {
            count++;
        }
    }
    return count;
}

int UsbPanel::shownRows() const
{
    if (!m_UsbOffered) {
        // The devices are not listed, whatever is known of them
        return 0;
    }
    qreal room = m_Room.height() - kGap - kHeader - 2 * kListPad - microphoneHeight() - cameraHeight() - kActions -
            footerHeight() - kShadow - 6;
    int most = qBound(1, (int)std::floor(room / kRow), kMostRows);
    return qMin((int)m_Entries.size(), most);
}

qreal UsbPanel::cardWidth() const
{
    return qMax<qreal>(240, qMin(kWidth, m_Room.width() - 2 * kShadow));
}

qreal UsbPanel::footerHeight() const
{
    // A low window gets the buttons without the words about the keys
    qreal least = m_UsbOffered ? kRow + 2 * kListPad : 0;
    return m_Room.height() >=
                   kGap + kHeader + least + microphoneHeight() + cameraHeight() + kActions + kFooter + kShadow + 6
               ? kFooter
               : 0;
}

qreal UsbPanel::listHeight() const
{
    if (!m_UsbOffered) {
        // Nothing to list
        return 0;
    }
    if (m_Entries.isEmpty()) {
        // A low window gets the words without the picture
        qreal room = m_Room.height() - kGap - kHeader - microphoneHeight() - cameraHeight() - kActions -
                footerHeight() - kShadow - 6;
        return qBound(kRow + 2 * kListPad, room, kEmpty);
    }
    return shownRows() * kRow + 2 * kListPad;
}

QRectF UsbPanel::cardRect() const
{
    qreal width = cardWidth();
    return QRectF(-width / 2, kGap, width,
                  kHeader + listHeight() + microphoneHeight() + cameraHeight() + kActions + footerHeight());
}

QRectF UsbPanel::rowRect(int index) const
{
    if (index < m_First || index >= m_First + shownRows()) {
        return QRectF();
    }
    QRectF card = cardRect();
    return QRectF(card.left() + 8,
                  card.top() + kHeader + kListPad + (index - m_First) * kRow,
                  card.width() - 16,
                  kRow);
}

QRectF UsbPanel::closeRect() const
{
    QRectF card = cardRect();
    return QRectF(card.right() - 16 - 28, card.top() + 16, 28, 28);
}

QRectF UsbPanel::buttonRect(Button button) const
{
    if (button == NoButton || (button == ButtonFullScreen && !m_CanToggle) ||
            (button == ButtonMicrophone && microphoneHeight() <= 0) ||
            (button == ButtonCamera && cameraHeight() <= 0)) {
        return QRectF();
    }

    QRectF card = cardRect();
    if (button == ButtonMicrophone) {
        // A row like those of the devices
        return QRectF(card.left() + 8, card.top() + kHeader + listHeight() + kListPad, card.width() - 16, kRow);
    }
    if (button == ButtonCamera) {
        // Under the row of the microphone, or in its place
        qreal above = microphoneHeight() > 0 ? microphoneHeight() : kListPad;
        return QRectF(card.left() + 8, card.top() + kHeader + listHeight() + above, card.width() - 16, kRow);
    }

    qreal left = card.left() + 16;
    qreal top = card.top() + kHeader + listHeight() + microphoneHeight() + cameraHeight() + (kActions - kButton) / 2;
    qreal width = card.width() - 32;
    if (!m_CanToggle) {
        return QRectF(left, top, width, kButton);
    }

    qreal half = (width - kButtonGap) / 2;
    return button == ButtonFullScreen ? QRectF(left, top, half, kButton)
                                      : QRectF(left + half + kButtonGap, top, half, kButton);
}

UsbPanel::Button UsbPanel::buttonAt(const QPointF& at) const
{
    for (Button button : {ButtonMicrophone, ButtonCamera, ButtonFullScreen, ButtonDisconnect}) {
        if ((button == ButtonMicrophone || button == ButtonCamera) && !buttonTakes(button)) {
            // Nothing to switch there
            continue;
        }
        if (buttonRect(button).contains(at)) {
            return button;
        }
    }
    return NoButton;
}

UsbPanel::Button UsbPanel::nextButton(Button from, int step) const
{
    // In the order they are on the card. Without a button to start from: from the first
    // one, or from the last
    static const Button kOrder[] = {ButtonMicrophone, ButtonCamera, ButtonFullScreen, ButtonDisconnect};
    const int count = sizeof(kOrder) / sizeof(kOrder[0]);

    int at = step > 0 ? -1 : count;
    for (int i = 0; i < count; i++) {
        if (kOrder[i] == from) {
            at = i;
        }
    }
    for (int i = at + step; i >= 0 && i < count; i += step) {
        Button button = kOrder[i];
        if (buttonTakes(button)) {
            return button;
        }
    }
    return NoButton;
}

UsbPanel::Wish::Kind UsbPanel::wishOf(Button button)
{
    switch (button) {
    case NoButton:
        break;
    case ButtonMicrophone:
        return Wish::Microphone;
    case ButtonCamera:
        return Wish::Camera;
    case ButtonFullScreen:
        return Wish::FullScreen;
    case ButtonDisconnect:
        return Wish::Disconnect;
    }
    return Wish::Nothing;
}

QRectF UsbPanel::gripRect() const
{
    return kGripRect;
}

QRectF UsbPanel::tabRect() const
{
    return kTabRect;
}

QSizeF UsbPanel::size() const
{
    if (m_Open) {
        QRectF card = cardRect();
        return QSizeF(card.width() + 2 * kShadow, card.bottom() + kShadow + 6);
    }
    return m_Hover ? kTabPicture : kGripPicture;
}

void UsbPanel::setFirst(int first)
{
    int last = qMax(0, (int)m_Entries.size() - shownRows());
    first = qBound(0, first, last);
    if (first != m_First) {
        m_First = first;
        touch();
    }
}

void UsbPanel::setButton(Button button)
{
    // One thing is picked at a time: a row or a button
    if (button != NoButton) {
        setCurrent(-1, false);
    }
    if (button != m_Button) {
        m_Button = button;
        touch();
    }
}

void UsbPanel::setCurrent(int index, bool show)
{
    if (index >= 0 && m_Button != NoButton) {
        m_Button = NoButton;
        touch();
    }
    if (index != m_Current) {
        m_Current = index;
        touch();
    }
    if (show && index >= 0) {
        if (index < m_First) {
            setFirst(index);
        }
        else if (index >= m_First + shownRows()) {
            setFirst(index - shownRows() + 1);
        }
    }
}

UsbPanel::Wish UsbPanel::wishFor(int index) const
{
    Wish wish;
    if (index < 0 || index >= m_Entries.size() || !m_Entries.at(index).allowed) {
        return wish;
    }
    wish.kind = m_Entries.at(index).state == UsbEntry::Idle ? Wish::Attach : Wish::Detach;
    wish.id = m_Entries.at(index).device.id();
    return wish;
}

bool UsbPanel::pointerMoved(const QPointF& at)
{
    if (!m_Open) {
        bool hover = (m_Hover ? kTabRect : kGripRect).contains(at);
        if (hover != m_Hover) {
            m_Hover = hover;
            touch();
        }
        return hover;
    }

    bool overClose = closeRect().contains(at);
    if (overClose != m_OverClose) {
        m_OverClose = overClose;
        touch();
    }

    int row = -1;
    for (int i = m_First; i < m_First + shownRows(); i++) {
        if (rowRect(i).contains(at)) {
            row = m_Entries.at(i).allowed ? i : -1;
            break;
        }
    }

    // The row picked with the keys stays picked while the pointer stays where it was
    if (row != m_PointerRow) {
        m_PointerRow = row;
        setCurrent(row, false);
    }

    // And so does the button
    Button button = buttonAt(at);
    if (button != m_PointerButton) {
        m_PointerButton = button;
        setButton(button);
    }
    return true;
}

void UsbPanel::pointerLeft()
{
    if (m_Open) {
        if (m_OverClose) {
            m_OverClose = false;
            touch();
        }
        if (m_PointerRow >= 0) {
            m_PointerRow = -1;
            setCurrent(-1, false);
        }
        if (m_PointerButton != NoButton) {
            m_PointerButton = NoButton;
            setButton(NoButton);
        }
    }
    else if (m_Hover) {
        m_Hover = false;
        touch();
    }
}

bool UsbPanel::pressed(const QPointF& at, Wish* wish)
{
    if (!m_Open) {
        if (!(m_Hover ? kTabRect : kGripRect).contains(at)) {
            return false;
        }
        setOpen(true);
        pointerMoved(at);
        return true;
    }

    if (closeRect().contains(at) || !cardRect().contains(at)) {
        setOpen(false);
        pointerMoved(at);
        return true;
    }

    // The pointer is where the click is, whether it was seen moving there or not
    Button button = buttonAt(at);
    m_PointerButton = button;
    if (button != NoButton) {
        m_PointerRow = -1;
        setButton(button);
        if (wish != nullptr) {
            wish->kind = wishOf(button);
        }
        return true;
    }

    for (int i = m_First; i < m_First + shownRows(); i++) {
        if (rowRect(i).contains(at)) {
            if (m_Entries.at(i).allowed) {
                m_PointerRow = i;
                setCurrent(i, false);
            }
            if (wish != nullptr) {
                *wish = wishFor(i);
            }
            break;
        }
    }
    return true;
}

void UsbPanel::wheel(int steps)
{
    if (m_Open && m_UsbOffered) {
        setFirst(m_First - steps);
    }
}

void UsbPanel::key(Key key, Wish* wish)
{
    if (!m_Open) {
        return;
    }

    // The devices that may not be redirected are passed over
    auto next = [this](int from, int step) {
        for (int i = from + step; m_UsbOffered && i >= 0 && i < m_Entries.size(); i += step) {
            if (m_Entries.at(i).allowed) {
                return i;
            }
        }
        return -1;
    };

    // The microphone and the buttons come after the devices, the one after the other
    int target = -1;
    switch (key) {
    case KeyUp:
        if (m_Button != NoButton) {
            Button before = nextButton(m_Button, -1);
            if (before != NoButton) {
                setButton(before);
                return;
            }
        }
        target = next(m_Current < 0 ? (int)m_Entries.size() : m_Current, -1);
        if (target < 0 && m_Current < 0 && m_Button == NoButton) {
            // No device to pick
            setButton(nextButton(NoButton, 1));
            return;
        }
        break;
    case KeyDown:
        if (m_Button != NoButton) {
            Button after = nextButton(m_Button, 1);
            if (after != NoButton) {
                setButton(after);
            }
            return;
        }
        target = next(m_Current, 1);
        if (target < 0) {
            setButton(nextButton(NoButton, 1));
            return;
        }
        break;
    case KeyLeft:
        if (m_Button == ButtonDisconnect && m_CanToggle) {
            setButton(ButtonFullScreen);
        }
        return;
    case KeyRight:
        if (m_Button == ButtonFullScreen) {
            setButton(ButtonDisconnect);
        }
        return;
    case KeyFirst:
        target = next(-1, 1);
        break;
    case KeyLast:
        target = next((int)m_Entries.size(), -1);
        break;
    case KeySwitch:
        if (wish == nullptr) {
            return;
        }
        if (m_Button != NoButton) {
            wish->kind = wishOf(m_Button);
        }
        else {
            *wish = wishFor(m_Current);
        }
        return;
    case KeyClose:
        setOpen(false);
        return;
    case KeyOther:
        return;
    }

    if (target >= 0) {
        setCurrent(target, true);
    }
}

QString UsbPanel::statusText(const UsbEntry& entry) const
{
    if (!entry.allowed) {
        return text(TextDenied);
    }
    if (entry.state == UsbEntry::Attached) {
        return text(TextAttached);
    }
    if (entry.state == UsbEntry::Starting) {
        // Given to the machine a while ago, and the system inside it has not noticed
        return entry.reason == QLatin1String("guest_silent") ? text(TextGuestSilent) : text(TextStarting);
    }
    if (entry.reason.startsWith(QLatin1String("claim:"))) {
        return text(TextClaim).arg(entry.reason.mid(6));
    }
    if (entry.reason == QLatin1String("driver")) {
        return text(TextDriver);
    }
    if (entry.reason.isEmpty()) {
        return text(TextIdle);
    }

    static const struct {
        const char* reason;
        Text text;
    } kReasons[] = {
        {"denied", TextDenied},
        {"mounted", TextMounted},
        {"disk_unknown", TextDiskUnknown},
        {"disk_mounted", TextUnmountFailed},
        {"disk_unmount_failed", TextUnmountFailed},
        {"disk_busy", TextDiskBusy},
        {"system", TextSystem},
        {"usbdk", TextUsbDk},
        {"windows", TextWindowsArm},
        {"no_slot", TextNoSlot},
        {"access", TextAccess},
        {"canceled", TextCanceled},
        {"open", TextOpen},
        {"slot", TextSlot},
        {"no_answer", TextNoAnswer},
        {"rejected", TextRejected},
        {"lost", TextLost},
    };
    for (const auto& known : kReasons) {
        if (entry.reason == QLatin1String(known.reason)) {
            return text(known.text);
        }
    }
    return text(TextError);
}

UsbPanel::Icon UsbPanel::iconOf(const UsbDevice& device)
{
    // What the device is for is told by its interfaces more often than by the device
    QVector<quint8> classes;
    classes.append(device.cls);
    for (const UsbInterface& iface : device.interfaces) {
        classes.append(iface.cls);
    }

    static const struct {
        quint8 cls;
        Icon icon;
    } kClasses[] = {
        {0x08, IconDrive},
        {0x0b, IconKey},
        {0x0e, IconCamera},
        {0x06, IconCamera},
        {0x07, IconPrinter},
        {0x01, IconSound},
    };
    for (const auto& known : kClasses) {
        if (classes.contains(known.cls)) {
            return known.icon;
        }
    }
    return IconPlug;
}

QImage UsbPanel::render(qreal scale) const
{
    QSizeF units = size();
    QImage picture(qMax(1, (int)std::ceil(units.width() * scale)),
                   qMax(1, (int)std::ceil(units.height() * scale)),
                   QImage::Format_ARGB32_Premultiplied);
    picture.fill(Qt::transparent);

    {
        QPainter painter(&picture);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.scale(scale, scale);
        painter.translate(units.width() / 2, 0);

        if (m_Open) {
            drawCard(painter);
        }
        else if (m_Hover) {
            drawTab(painter);
        }
        else {
            drawGrip(painter);
        }
    }

    return picture.convertToFormat(QImage::Format_ARGB32);
}

void UsbPanel::drawGrip(QPainter& painter) const
{
    // Hangs from the edge of the window: the upper half of the shape is cut off
    QRectF shape = kGripShape.adjusted(0, -kGripShape.height(), 0, 0);
    qreal radius = kGripShape.height();

    painter.setPen(Qt::NoPen);
    painter.setBrush(faded(Qt::black, 0.35));
    painter.drawRoundedRect(shape.adjusted(-1.5, 0, 1.5, 1.5), radius + 1.5, radius + 1.5);
    painter.setBrush(attachedCount() > 0 ? kAccent : faded(kInk, 0.8));
    painter.drawRoundedRect(shape, radius, radius);

    if (hasMicrophoneMark()) {
        // The virtual machine hears this computer
        QRectF mark = kGripMark.adjusted(0, -kGripMark.height(), 0, 0);
        painter.setBrush(faded(Qt::black, 0.35));
        painter.drawRoundedRect(mark.adjusted(-1.5, 0, 1.5, 1.5), radius + 1.5, radius + 1.5);
        painter.setBrush(kDanger);
        painter.drawRoundedRect(mark, radius, radius);
    }

    if (hasCameraMark()) {
        // The virtual machine sees what is before this computer
        QRectF mark = kGripCameraMark.adjusted(0, -kGripCameraMark.height(), 0, 0);
        painter.setBrush(faded(Qt::black, 0.35));
        painter.drawRoundedRect(mark.adjusted(-1.5, 0, 1.5, 1.5), radius + 1.5, radius + 1.5);
        painter.setBrush(kDanger);
        painter.drawRoundedRect(mark, radius, radius);
    }
}

void UsbPanel::drawTab(QPainter& painter) const
{
    QRectF shape = kTabShape.adjusted(0, -kRadius, 0, 0);

    painter.setPen(Qt::NoPen);
    for (int i = 6; i >= 1; i--) {
        painter.setBrush(faded(Qt::black, 0.035));
        painter.drawRoundedRect(shape.adjusted(-i, 0, i, i + 2), kRadius + i, kRadius + i);
    }
    painter.setBrush(kSurface);
    painter.setPen(QPen(kBorder, 1));
    painter.drawRoundedRect(shape, kRadius, kRadius);

    QFont bold = fontOf(true, 12);
    QFont medium = fontOf(false, 12);
    qreal middle = kTabShape.center().y() - 0.5;

    // While the virtual machine hears this computer, the sign of the tab is a red microphone;
    // while it only sees what is before this computer, a red camera
    bool mark = hasMicrophoneMark() || hasCameraMark();
    Icon markIcon = hasMicrophoneMark() ? IconMicrophone : IconCamera;

    if (!m_UsbOffered) {
        // No devices to count: the panel is for the stream window alone
        QString name = text(TextSession);
        qreal nameWidth = QFontMetricsF(bold).horizontalAdvance(name);
        qreal x = -(18 + 6 + nameWidth) / 2;

        drawIcon(painter, mark ? markIcon : IconScreen, QPointF(x + 9, middle), mark ? kDanger : kAccent);
        painter.setFont(bold);
        painter.setPen(kInk);
        painter.drawText(QRectF(x + 18 + 6, middle - 10, nameWidth + 2, 20), Qt::AlignLeft | Qt::AlignVCenter, name);
        return;
    }

    int attached = attachedCount();
    QString count = QStringLiteral("%1/%2").arg(attached).arg(m_SlotCount);

    qreal nameWidth = QFontMetricsF(bold).horizontalAdvance(QStringLiteral("USB"));
    qreal countWidth = QFontMetricsF(medium).horizontalAdvance(count);

    qreal width = 18 + 6 + nameWidth + 8 + countWidth;
    qreal x = -width / 2;

    drawIcon(painter, mark ? markIcon : IconPlug, QPointF(x + 9, middle), mark ? kDanger : kAccent);
    x += 18 + 6;

    painter.setFont(bold);
    painter.setPen(kInk);
    painter.drawText(QRectF(x, middle - 10, nameWidth + 2, 20), Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("USB"));
    x += nameWidth + 8;

    painter.setFont(medium);
    painter.setPen(attached > 0 ? kAccentHover : kMuted);
    painter.drawText(QRectF(x, middle - 10, countWidth + 2, 20), Qt::AlignLeft | Qt::AlignVCenter, count);
}

void UsbPanel::drawCard(QPainter& painter) const
{
    QRectF card = cardRect();

    painter.setPen(Qt::NoPen);
    for (int i = 14; i >= 1; i--) {
        painter.setBrush(faded(Qt::black, 0.022));
        painter.drawRoundedRect(card.adjusted(-i, -i + 5, i, i + 5), kRadius + i, kRadius + i);
    }

    painter.setBrush(kSurface);
    painter.setPen(QPen(kBorder, 1));
    painter.drawRoundedRect(card, kRadius, kRadius);

    // The header
    QRectF tile(card.left() + 18, card.top() + 12, 36, 36);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kNavy);
    painter.drawRoundedRect(tile, kSmallRadius, kSmallRadius);
    drawIcon(painter, m_UsbOffered ? IconPlug : IconScreen, tile.center(), kAccent);

    QRectF close = closeRect();
    qreal textLeft = card.left() + kTextLeft;
    qreal textWidth = close.left() - 10 - textLeft;

    painter.setFont(fontOf(true, 15));
    painter.setPen(kInk);
    painter.drawText(QRectF(textLeft, card.top() + 11, textWidth, 20), Qt::AlignLeft | Qt::AlignVCenter,
                     text(m_UsbOffered ? TextTitle : TextSession));

    QFont small = fontOf(false, 12);
    painter.setFont(small);
    painter.setPen(kMuted);
    painter.drawText(QRectF(textLeft, card.top() + 31, textWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(small).elidedText(m_UsbOffered ? text(TextUsed).arg(attachedCount()).arg(m_SlotCount)
                                                                  : text(TextNoUsb),
                                                     Qt::ElideRight, textWidth));

    if (m_OverClose) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(kRaised);
        painter.drawRoundedRect(close, kSmallRadius, kSmallRadius);
    }
    QPen cross(m_OverClose ? kInk : kMuted, 1.7);
    cross.setCapStyle(Qt::RoundCap);
    painter.setPen(cross);
    QPointF middle = close.center();
    painter.drawLine(middle + QPointF(-4.5, -4.5), middle + QPointF(4.5, 4.5));
    painter.drawLine(middle + QPointF(-4.5, 4.5), middle + QPointF(4.5, -4.5));

    qreal listTop = card.top() + kHeader;
    qreal listBottom = listTop + listHeight();

    painter.setPen(QPen(kBorder, 1));
    painter.drawLine(QPointF(card.left() + 1, listTop), QPointF(card.right() - 1, listTop));
    if (listBottom > listTop) {
        painter.drawLine(QPointF(card.left() + 1, listBottom), QPointF(card.right() - 1, listBottom));
    }

    // The devices
    if (!m_UsbOffered) {
        // Not in this session
    }
    else if (m_Entries.isEmpty()) {
        painter.setFont(fontOf(false, 13));
        if (listHeight() < kEmpty) {
            painter.setPen(kMuted);
            painter.drawText(QRectF(card.left() + 16, listTop, card.width() - 32, listHeight()),
                             Qt::AlignHCenter | Qt::AlignVCenter, text(TextEmpty));
        }
        else {
            QPointF center(card.center().x(), listTop + kEmpty / 2 - 12);
            painter.setPen(Qt::NoPen);
            painter.setBrush(kRaised);
            painter.drawEllipse(center, 20, 20);
            drawIcon(painter, IconPlug, center, kMuted);

            painter.setPen(kMuted);
            painter.drawText(QRectF(card.left() + 16, center.y() + 26, card.width() - 32, 20),
                             Qt::AlignHCenter | Qt::AlignVCenter, text(TextEmpty));
        }
    }
    else {
        int shown = shownRows();
        for (int i = m_First; i < m_First + shown; i++) {
            drawRow(painter, i, rowRect(i));
        }

        if (m_Entries.size() > shown) {
            // How much of the list is seen, and where
            qreal trackTop = listTop + kListPad + 4;
            qreal trackHeight = shown * kRow - 8;
            qreal thumbHeight = qMax<qreal>(16, trackHeight * shown / m_Entries.size());
            qreal thumbTop = trackTop + (trackHeight - thumbHeight) * m_First / (m_Entries.size() - shown);

            painter.setPen(Qt::NoPen);
            painter.setBrush(kDisabled);
            painter.drawRoundedRect(QRectF(card.right() - 6, thumbTop, 3, thumbHeight), 1.5, 1.5);
        }
    }

    // The microphone and the camera of this computer
    drawMedia(painter, ButtonMicrophone);
    drawMedia(painter, ButtonCamera);

    // The stream window itself
    drawButton(painter, ButtonFullScreen);
    drawButton(painter, ButtonDisconnect);

    // What the keys do
    if (footerHeight() <= 0) {
        return;
    }
    qreal x = card.left() + 18;
    qreal y = listBottom + microphoneHeight() + cameraHeight() + kActions + kFooter / 2 - 3;
    qreal right = card.right() - 16;

    const struct {
        QStringList keys;
        Text text;
    } hints[] = {
        {{QStringLiteral("up"), QStringLiteral("down")}, TextHintMove},
        {{QStringLiteral("Enter")}, TextHintSwitch},
        {{QStringLiteral("Esc")}, TextHintClose},
    };
    for (const auto& hint : hints) {
        if (!drawHint(painter, &x, y, hint.keys, text(hint.text), right)) {
            break;
        }
        x += 14;
    }
}

void UsbPanel::drawRow(QPainter& painter, int index, const QRectF& rect) const
{
    const UsbEntry& entry = m_Entries.at(index);
    bool attached = entry.allowed && entry.state == UsbEntry::Attached;
    bool starting = entry.allowed && entry.state == UsbEntry::Starting;

    if (index == m_Current) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(kRaised);
        painter.drawRoundedRect(rect.adjusted(0, 2, 0, -2), kSmallRadius, kSmallRadius);
    }

    QRectF tile(rect.left() + 10, rect.center().y() - 18, 36, 36);
    painter.setPen(Qt::NoPen);
    painter.setBrush(attached ? faded(kAccent, 0.16) : index == m_Current ? kBorder : kRaised);
    painter.drawRoundedRect(tile, kSmallRadius, kSmallRadius);
    drawIcon(painter, iconOf(entry.device), tile.center(),
             !entry.allowed ? kDisabled : attached ? kAccent : starting ? kAccentHover : kMuted);

    qreal textLeft = rect.left() + kTextLeft - 8 + 2;
    qreal textWidth = rect.right() - kSwitchRight - kSwitch.width() - 12 - textLeft;

    QFont nameFont = fontOf(false, 14);
    painter.setFont(nameFont);
    painter.setPen(entry.allowed ? kInk : faded(kMuted, 0.8));
    painter.drawText(QRectF(textLeft, rect.top() + 9, textWidth, 20), Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(nameFont).elidedText(entry.device.label(), Qt::ElideRight, textWidth));

    QColor statusColor = kMuted;
    if (!entry.allowed) {
        statusColor = faded(kMuted, 0.65);
    }
    else if (attached) {
        statusColor = kSuccess;
    }
    else if (starting) {
        statusColor = entry.reason == QLatin1String("guest_silent") ? kWarning : kAccentHover;
    }
    else if (entry.reason == QLatin1String("mounted") ||
             entry.reason == QLatin1String("system") ||
             entry.reason == QLatin1String("driver") ||
             entry.reason == QLatin1String("usbdk") ||
             entry.reason == QLatin1String("windows") ||
             entry.reason == QLatin1String("no_slot") ||
             entry.reason == QLatin1String("canceled")) {
        statusColor = kWarning;
    }
    else if (!entry.reason.isEmpty()) {
        statusColor = kDanger;
    }

    QFont statusFont = fontOf(false, 12);
    painter.setFont(statusFont);
    painter.setPen(statusColor);
    painter.drawText(QRectF(textLeft, rect.top() + 29, textWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(statusFont).elidedText(statusText(entry), Qt::ElideRight, textWidth));

    drawSwitch(painter,
               QRectF(rect.right() - kSwitchRight - kSwitch.width(),
                      rect.center().y() - kSwitch.height() / 2,
                      kSwitch.width(), kSwitch.height()),
               entry);
}

void UsbPanel::drawSwitch(QPainter& painter, const QRectF& rect, const UsbEntry& entry) const
{
    if (!entry.allowed) {
        // A lock in place of the switch
        QPointF center = rect.center();
        QPen pen(kDisabled, 1.7);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);

        QPainterPath shackle;
        shackle.moveTo(center + QPointF(-3.5, -1));
        shackle.lineTo(center + QPointF(-3.5, -4));
        shackle.arcTo(QRectF(center + QPointF(-3.5, -7.5), QSizeF(7, 7)), 180, -180);
        shackle.lineTo(center + QPointF(3.5, -1));
        painter.drawPath(shackle);
        painter.drawRoundedRect(QRectF(center + QPointF(-6, -1), QSizeF(12, 9)), 2, 2);
        return;
    }

    drawToggle(painter, rect, entry.state != UsbEntry::Idle, entry.state == UsbEntry::Starting, false);
}

void UsbPanel::drawToggle(QPainter& painter, const QRectF& rect, bool on, bool faint, bool dead) const
{
    qreal radius = rect.height() / 2;

    painter.setPen(Qt::NoPen);
    painter.setBrush(dead ? faded(kDisabled, 0.5) : on ? (faint ? faded(kAccent, 0.45) : kAccent) : kDisabled);
    painter.drawRoundedRect(rect, radius, radius);

    QPointF knob(on && !dead ? rect.right() - radius : rect.left() + radius, rect.center().y());
    painter.setBrush(dead ? kDisabled : on ? QColor(Qt::white) : QColor(0xcb, 0xd5, 0xe1));
    painter.drawEllipse(knob, radius - 3, radius - 3);
}

void UsbPanel::drawMedia(QPainter& painter, Button button) const
{
    QRectF rect = buttonRect(button);
    if (rect.isEmpty()) {
        return;
    }

    bool camera = button == ButtonCamera;
    // The camera that waits for a program is switched on, but nobody sees the picture
    bool on = camera ? m_Camera == CameraOn || m_Camera == CameraWaiting : m_Microphone == MicrophoneOn;
    bool live = camera ? m_Camera == CameraOn : on;
    bool quiet = camera ? m_Camera == CameraOff || m_Camera == CameraWaiting : m_Microphone == MicrophoneOff;
    bool takes = buttonTakes(button);
    bool picked = m_Button == button;

    if (picked) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(kRaised);
        painter.drawRoundedRect(rect.adjusted(0, 2, 0, -2), kSmallRadius, kSmallRadius);
    }

    QRectF tile(rect.left() + 10, rect.center().y() - 18, 36, 36);
    painter.setPen(Qt::NoPen);
    painter.setBrush(on ? faded(kAccent, 0.16) : picked ? kBorder : kRaised);
    painter.drawRoundedRect(tile, kSmallRadius, kSmallRadius);
    drawIcon(painter, camera ? IconCamera : IconMicrophone, tile.center(), !takes ? kDisabled : on ? kAccent : kMuted);

    qreal textLeft = rect.left() + kTextLeft - 8 + 2;
    qreal textWidth = rect.right() - kSwitchRight - kSwitch.width() - 12 - textLeft;

    QFont nameFont = fontOf(false, 14);
    painter.setFont(nameFont);
    painter.setPen(takes ? kInk : faded(kMuted, 0.8));
    painter.drawText(QRectF(textLeft, rect.top() + 9, textWidth, 20), Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(nameFont).elidedText(text(camera ? TextCamera : TextMicrophone), Qt::ElideRight, textWidth));

    QFont statusFont = fontOf(false, 12);
    painter.setFont(statusFont);
    painter.setPen(live ? kSuccess : quiet ? kMuted : kWarning);
    painter.drawText(QRectF(textLeft, rect.top() + 29, textWidth, 18), Qt::AlignLeft | Qt::AlignVCenter,
                     QFontMetricsF(statusFont).elidedText(camera ? cameraText() : microphoneText(), Qt::ElideRight, textWidth));

    drawToggle(painter,
               QRectF(rect.right() - kSwitchRight - kSwitch.width(),
                      rect.center().y() - kSwitch.height() / 2,
                      kSwitch.width(), kSwitch.height()),
               on, false, !takes);
}

void UsbPanel::drawButton(QPainter& painter, Button button) const
{
    QRectF rect = buttonRect(button);
    if (rect.isEmpty()) {
        return;
    }

    // The one that ends the stream is in the colour of a warning
    bool picked = button == m_Button;
    bool leave = button == ButtonDisconnect;
    QColor ink = leave ? kDanger : kInk;

    painter.setPen(QPen(leave ? faded(kDanger, picked ? 0.9 : 0.4) : picked ? kAccent : kBorder, 1));
    painter.setBrush(leave ? faded(kDanger, picked ? 0.22 : 0.08) : picked ? kBorder : kRaised);
    painter.drawRoundedRect(rect, kSmallRadius, kSmallRadius);

    Icon icon = leave ? IconLeave : m_FullScreen ? IconShrink : IconExpand;
    QString label = text(leave ? TextDisconnect : m_FullScreen ? TextWindowed : TextFullScreen);

    QFont font = fontOf(false, 13);
    qreal labelWidth = QFontMetricsF(font).horizontalAdvance(label);
    qreal width = 18 + 7 + labelWidth;
    if (width > rect.width() - 16) {
        // A narrow card: the sign without the word
        drawIcon(painter, icon, rect.center(), ink);
        return;
    }

    qreal x = rect.center().x() - width / 2;
    drawIcon(painter, icon, QPointF(x + 9, rect.center().y()), ink);
    painter.setFont(font);
    painter.setPen(ink);
    painter.drawText(QRectF(x + 18 + 7, rect.top(), labelWidth + 2, rect.height() - 1),
                     Qt::AlignLeft | Qt::AlignVCenter, label);
}

void UsbPanel::drawIcon(QPainter& painter, Icon icon, const QPointF& center, const QColor& color) const
{
    // Drawn in a box of 24 by 24 around the given point
    painter.save();
    painter.translate(center.x() - 10, center.y() - 10);
    painter.scale(20.0 / 24, 20.0 / 24);

    QPen pen(color, 1.9);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    QPainterPath path;
    switch (icon) {
    case IconPlug:
        // The sign of USB: a stem with an arrow, a branch that ends with a circle and a
        // branch that ends with a square
        path.moveTo(12, 19);
        path.lineTo(12, 5.5);
        path.moveTo(12, 16.5);
        path.lineTo(7, 13);
        path.lineTo(7, 10.8);
        path.moveTo(12, 13.5);
        path.lineTo(17, 10.5);
        path.lineTo(17, 9);
        painter.drawPath(path);

        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(12, 20), 2.3, 2.3);
        painter.drawEllipse(QPointF(7, 9.2), 1.9, 1.9);
        painter.drawRect(QRectF(15.3, 5.6, 3.4, 3.4));
        {
            QPainterPath arrow;
            arrow.moveTo(12, 1.8);
            arrow.lineTo(9.3, 6.2);
            arrow.lineTo(14.7, 6.2);
            arrow.closeSubpath();
            painter.drawPath(arrow);
        }
        break;

    case IconDrive:
        // A memory stick
        painter.drawRoundedRect(QRectF(6.5, 9, 11, 12.5), 2.2, 2.2);
        path.moveTo(8.8, 9);
        path.lineTo(8.8, 3.2);
        path.lineTo(15.2, 3.2);
        path.lineTo(15.2, 9);
        painter.drawPath(path);
        painter.drawLine(QPointF(11, 5.8), QPointF(11, 6.2));
        painter.drawLine(QPointF(13, 5.8), QPointF(13, 6.2));
        break;

    case IconKey:
        // A token
        painter.drawEllipse(QPointF(7.8, 15.8), 4.8, 4.8);
        painter.drawLine(QPointF(11.3, 12.3), QPointF(20.5, 3.2));
        painter.drawLine(QPointF(15.2, 8.5), QPointF(18, 11.3));
        painter.drawLine(QPointF(18.2, 5.5), QPointF(20.6, 7.9));
        break;

    case IconCamera:
        path.moveTo(8.2, 7);
        path.lineTo(9.8, 4.2);
        path.lineTo(14.2, 4.2);
        path.lineTo(15.8, 7);
        painter.drawPath(path);
        painter.drawRoundedRect(QRectF(2.8, 7, 18.4, 13), 2.4, 2.4);
        painter.drawEllipse(QPointF(12, 13.5), 3.3, 3.3);
        break;

    case IconPrinter:
        // A printer or a scanner
        painter.drawRect(QRectF(7, 3.2, 10, 5.3));
        painter.drawRoundedRect(QRectF(3, 8.5, 18, 8.5), 2.2, 2.2);
        painter.setBrush(kSurface);
        painter.drawRect(QRectF(7, 13.8, 10, 7));
        break;

    case IconSound:
        path.moveTo(3.5, 9.5);
        path.lineTo(7.5, 9.5);
        path.lineTo(12.5, 5.2);
        path.lineTo(12.5, 18.8);
        path.lineTo(7.5, 14.5);
        path.lineTo(3.5, 14.5);
        path.closeSubpath();
        path.moveTo(16, 9);
        path.cubicTo(17.6, 10.6, 17.6, 13.4, 16, 15);
        path.moveTo(18.8, 6.4);
        path.cubicTo(21.8, 9.4, 21.8, 14.6, 18.8, 17.6);
        painter.drawPath(path);
        break;

    case IconScreen:
        // A display on its stand
        painter.drawRoundedRect(QRectF(3, 4.5, 18, 12), 2.2, 2.2);
        painter.drawLine(QPointF(12, 16.5), QPointF(12, 20));
        painter.drawLine(QPointF(8, 20), QPointF(16, 20));
        break;

    case IconExpand:
        // The corners of the screen, the window grows to them
        path.moveTo(4, 9);
        path.lineTo(4, 4);
        path.lineTo(9, 4);
        path.moveTo(15, 4);
        path.lineTo(20, 4);
        path.lineTo(20, 9);
        path.moveTo(20, 15);
        path.lineTo(20, 20);
        path.lineTo(15, 20);
        path.moveTo(9, 20);
        path.lineTo(4, 20);
        path.lineTo(4, 15);
        painter.drawPath(path);
        break;

    case IconShrink:
        // The same corners turned inside out
        path.moveTo(9, 4);
        path.lineTo(9, 9);
        path.lineTo(4, 9);
        path.moveTo(20, 9);
        path.lineTo(15, 9);
        path.lineTo(15, 4);
        path.moveTo(15, 20);
        path.lineTo(15, 15);
        path.lineTo(20, 15);
        path.moveTo(4, 15);
        path.lineTo(9, 15);
        path.lineTo(9, 20);
        painter.drawPath(path);
        break;

    case IconLeave:
        // A door and an arrow out of it
        path.moveTo(10, 3.5);
        path.lineTo(5, 3.5);
        path.lineTo(5, 20.5);
        path.lineTo(10, 20.5);
        path.moveTo(10.5, 12);
        path.lineTo(20, 12);
        path.moveTo(16, 8);
        path.lineTo(20, 12);
        path.lineTo(16, 16);
        painter.drawPath(path);
        break;

    case IconMicrophone:
        // The capsule, the holder under it and the stand
        painter.drawRoundedRect(QRectF(9, 2.5, 6, 11.5), 3, 3);
        path.moveTo(5.5, 11);
        path.cubicTo(5.5, 19.4, 18.5, 19.4, 18.5, 11);
        path.moveTo(12, 17.3);
        path.lineTo(12, 21);
        path.moveTo(8.5, 21);
        path.lineTo(15.5, 21);
        painter.drawPath(path);
        break;
    }

    painter.restore();
}

bool UsbPanel::drawHint(QPainter& painter, qreal* left, qreal y, const QStringList& keys,
                        const QString& text, qreal right) const
{
    qreal x = *left;

    QFont keyFont = fontOf(false, 10);
    QFont textFont = fontOf(false, 11);
    QFontMetricsF keyMetrics(keyFont);

    QList<qreal> widths;
    qreal width = 0;
    for (const QString& key : keys) {
        bool arrow = key == QLatin1String("up") || key == QLatin1String("down");
        qreal keyWidth = arrow ? kKeyHeight : qMax(kKeyHeight, keyMetrics.horizontalAdvance(key) + 2 * kKeyPad);
        widths.append(keyWidth);
        width += keyWidth + 3;
    }
    qreal textWidth = QFontMetricsF(textFont).horizontalAdvance(text);
    width += 3 + textWidth;

    // Does not fit: the card is narrow
    if (x + width > right) {
        return false;
    }

    for (int i = 0; i < keys.size(); i++) {
        QRectF cap(x, y - kKeyHeight / 2, widths.at(i), kKeyHeight);
        painter.setPen(QPen(kBorder, 1));
        painter.setBrush(kRaised);
        painter.drawRoundedRect(cap, 5, 5);

        const QString& key = keys.at(i);
        if (key == QLatin1String("up") || key == QLatin1String("down")) {
            qreal way = key == QLatin1String("up") ? -1 : 1;
            QPointF center = cap.center();
            QPen pen(kMuted, 1.4);
            pen.setCapStyle(Qt::RoundCap);
            pen.setJoinStyle(Qt::RoundJoin);
            painter.setPen(pen);

            QPainterPath arrow;
            arrow.moveTo(center + QPointF(0, -4 * way));
            arrow.lineTo(center + QPointF(0, 4 * way));
            arrow.moveTo(center + QPointF(-3, 1 * way));
            arrow.lineTo(center + QPointF(0, 4 * way));
            arrow.lineTo(center + QPointF(3, 1 * way));
            painter.setBrush(Qt::NoBrush);
            painter.drawPath(arrow);
        }
        else {
            painter.setFont(keyFont);
            painter.setPen(kMuted);
            painter.drawText(cap, Qt::AlignCenter, key);
        }
        x += widths.at(i) + 3;
    }

    x += 3;
    painter.setFont(textFont);
    painter.setPen(kMuted);
    painter.drawText(QRectF(x, y - 10, textWidth + 2, 20), Qt::AlignLeft | Qt::AlignVCenter, text);
    *left = x + textWidth;
    return true;
}

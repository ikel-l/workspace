#include "usbaccess.h"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QtDebug>

// A password may have to be typed
#define USB_ACCESS_WAIT_MS 120000
#define USB_ACCESS_STEP_MS 200

static QStringList s_Helpers;

void UsbAccess::setHelpers(const QStringList& helpers)
{
    s_Helpers = helpers;
}

static QString findHelper()
{
    QStringList helpers = s_Helpers;
    if (helpers.isEmpty()) {
        helpers << QStringLiteral("/usr/libexec/gorizont-spice-client-glib-usb-acl-helper")
                << QStringLiteral("/usr/lib/gorizont-spice-client-glib-usb-acl-helper")
                << QStringLiteral("/usr/libexec/spice-client-glib-usb-acl-helper")
                << QStringLiteral("/usr/libexec/spice-gtk-x86_64/spice-client-glib-usb-acl-helper")
                << QStringLiteral("/usr/lib/spice-gtk/spice-client-glib-usb-acl-helper")
                << QStringLiteral("/usr/lib/x86_64-linux-gnu/spice-gtk/spice-client-glib-usb-acl-helper")
                << QStringLiteral("/usr/lib/aarch64-linux-gnu/spice-gtk/spice-client-glib-usb-acl-helper");
    }

    for (const QString& helper : helpers) {
        QFileInfo info(helper);
        if (info.isFile() && info.isExecutable()) {
            return helper;
        }
    }
    return QString();
}

UsbAccess::UsbAccess()
    : m_Helper(nullptr)
{
}

UsbAccess::~UsbAccess()
{
    release();
}

UsbAccess::Result UsbAccess::grant(int bus, int address, const std::atomic<bool>& stop)
{
    release();

    QString path = findHelper();
    if (path.isEmpty()) {
        return Unavailable;
    }

    m_Helper = new QProcess();
    m_Helper->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    m_Helper->start(path, QStringList());
    if (!m_Helper->waitForStarted(5000)) {
        qWarning() << "USB:" << path << "does not start:" << m_Helper->errorString();
        release();
        return Unavailable;
    }

    m_Helper->write(QStringLiteral("%1 %2\n").arg(bus).arg(address).toLatin1());

    // One line: SUCCESS, CANCELED, "Not authorized" or what went wrong
    QByteArray answer;
    QElapsedTimer timer;
    timer.start();
    while (!answer.contains('\n') && !stop && timer.elapsed() < USB_ACCESS_WAIT_MS) {
        if (m_Helper->waitForReadyRead(USB_ACCESS_STEP_MS)) {
            answer += m_Helper->readAll();
        }
        else if (m_Helper->state() == QProcess::NotRunning) {
            answer += m_Helper->readAll();
            break;
        }
    }
    answer = answer.trimmed();

    if (answer == "SUCCESS") {
        return Granted;
    }

    Result result = Refused;
    if (stop || answer == "CANCELED") {
        result = Canceled;
    }
    else {
        qWarning() << "USB:" << path << "gave no access:"
                   << (answer.isEmpty() ? QByteArray("no answer") : answer.left(200));
    }
    release();
    return result;
}

void UsbAccess::release()
{
    if (m_Helper == nullptr) {
        return;
    }

    // The helper takes the access back and ends when there is nothing more to read
    if (m_Helper->state() != QProcess::NotRunning) {
        m_Helper->closeWriteChannel();
        if (!m_Helper->waitForFinished(3000)) {
            m_Helper->kill();
            m_Helper->waitForFinished(1000);
        }
    }
    delete m_Helper;
    m_Helper = nullptr;
}

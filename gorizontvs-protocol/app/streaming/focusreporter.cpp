#include "focusreporter.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>
#include <QtDebug>
#include <QtGlobal>

#define FOCUS_CHANNEL_ENV "GORIZONTVS_FOCUS_CHANNEL"
#define FOCUS_GREETING "GVSFOCUS1 "

// The client may be busy with somebody who connected before us, or not listening yet
#define FOCUS_RETRY_DELAY_MS 1000
#define FOCUS_MAX_ATTEMPTS 10

// A connection that lived this long was a working one: what follows it starts from scratch
#define FOCUS_STABLE_MS 10000

// Lives in the thread of the reporter, which runs an event loop of its own: the thread of the
// stream processes no Qt events while the stream is running
class FocusReporterWorker : public QObject
{
public:
    // Posted by report(). Posting is all that other threads ever do with the worker
    class StateEvent : public QEvent
    {
    public:
        // focused: 1, 0 or -1 for "nothing to say yet, just be there"
        explicit StateEvent(int focused)
            : QEvent(type()),
              m_Focused(focused)
        {
        }

        static QEvent::Type type()
        {
            static const int s_Type = QEvent::registerEventType();
            return static_cast<QEvent::Type>(s_Type);
        }

        int m_Focused;
    };

    FocusReporterWorker(quint16 port, const QByteArray& token)
        : m_Port(port),
          m_Token(token),
          m_Socket(nullptr),
          m_Focused(-1),
          m_Sent(-1),
          m_Attempts(0),
          m_RetryPending(false),
          m_GaveUp(false)
    {
    }

protected:
    void customEvent(QEvent* event) override
    {
        if (event->type() != StateEvent::type()) {
            return;
        }

        int focused = static_cast<StateEvent*>(event)->m_Focused;
        if (focused >= 0) {
            m_Focused = focused;
        }
        flush();
    }

private:
    void flush()
    {
        if (m_GaveUp) {
            return;
        }

        if (m_Socket == nullptr) {
            m_Socket = new QTcpSocket(this);
            QObject::connect(m_Socket, &QTcpSocket::connected, this, [this]() {
                m_Sent = -1;
                m_Connected.start();
                m_Socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
                m_Socket->write(QByteArray(FOCUS_GREETING) + m_Token + '\n');
                m_Socket->flush();
                flush();
            });
            QObject::connect(m_Socket, &QTcpSocket::disconnected, this, [this]() {
                lost();
            });
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
            QObject::connect(m_Socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
                lost();
            });
#else
            QObject::connect(m_Socket,
                             static_cast<void (QAbstractSocket::*)(QAbstractSocket::SocketError)>(&QAbstractSocket::error),
                             this, [this](QAbstractSocket::SocketError) {
                lost();
            });
#endif
        }

        if (m_Socket->state() == QAbstractSocket::ConnectedState) {
            if (m_Focused >= 0 && m_Sent != m_Focused) {
                m_Socket->write(m_Focused ? "1\n" : "0\n");
                m_Socket->flush();
                m_Sent = m_Focused;
            }
        }
        else if (m_Socket->state() == QAbstractSocket::UnconnectedState && !m_RetryPending) {
            m_Attempts++;
            m_Socket->connectToHost(QHostAddress(QHostAddress::LocalHost), m_Port);
        }
    }

    void lost()
    {
        // Whatever was sent is not known to the next connection
        m_Sent = -1;

        if (m_RetryPending || m_GaveUp) {
            return;
        }

        if (m_Connected.isValid()) {
            if (m_Connected.elapsed() >= FOCUS_STABLE_MS) {
                m_Attempts = 0;
            }
            m_Connected.invalidate();
        }

        if (m_Attempts >= FOCUS_MAX_ATTEMPTS) {
            m_GaveUp = true;
            m_Socket->abort();
            qWarning() << "Focus of the stream window is not reported any more: the GorizontVS client does not answer";
            return;
        }

        m_RetryPending = true;
        QTimer::singleShot(FOCUS_RETRY_DELAY_MS, this, [this]() {
            m_RetryPending = false;
            if (m_Socket->state() != QAbstractSocket::UnconnectedState) {
                // Half open or half closed: start over
                m_Socket->abort();
            }
            flush();
        });
    }

    quint16 m_Port;
    QByteArray m_Token;
    QTcpSocket* m_Socket;
    QElapsedTimer m_Connected;
    int m_Focused;
    int m_Sent;
    int m_Attempts;
    bool m_RetryPending;
    bool m_GaveUp;
};

static bool isToken(const QByteArray& token)
{
    if (token.isEmpty() || token.size() > 64) {
        return false;
    }

    for (char c : token) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) {
            return false;
        }
    }

    return true;
}

FocusReporter::FocusReporter()
    : m_Worker(nullptr)
{
    // Read once and removed: programs started by this one have no business with the channel
    static QByteArray s_Channel;
    static bool s_ChannelRead = false;
    if (!s_ChannelRead) {
        s_ChannelRead = true;
        s_Channel = qgetenv(FOCUS_CHANNEL_ENV);
        qunsetenv(FOCUS_CHANNEL_ENV);
    }

    if (s_Channel.isEmpty()) {
        return;
    }

    int colon = s_Channel.indexOf(':');
    bool ok = false;
    uint port = colon > 0 ? s_Channel.left(colon).toUInt(&ok) : 0;
    QByteArray token = s_Channel.mid(colon + 1);
    if (!ok || port == 0 || port > 65535 || !isToken(token)) {
        qWarning() << "Focus of the stream window is not reported:" << FOCUS_CHANNEL_ENV << "is not <port>:<token>";
        return;
    }

    m_Worker = new FocusReporterWorker(static_cast<quint16>(port), token);
    m_Worker->moveToThread(&m_Thread);
    QObject::connect(&m_Thread, &QThread::finished, m_Worker, &QObject::deleteLater);
    m_Thread.setObjectName(QStringLiteral("FocusReporter"));
    m_Thread.start();

    // Be there before there is anything to say: the client tells an older program, which never
    // comes, from one that is still starting the stream
    QCoreApplication::postEvent(m_Worker, new FocusReporterWorker::StateEvent(-1));

    qInfo() << "Focus of the stream window is reported to the GorizontVS client on port" << port;
}

FocusReporter::~FocusReporter()
{
    if (m_Worker != nullptr) {
        // The worker and its socket are deleted by the thread on its way out
        m_Thread.quit();
        m_Thread.wait();
    }
}

void FocusReporter::report(bool focused)
{
    if (m_Worker != nullptr) {
        // Handled in the thread of the worker, in the order of the calls
        QCoreApplication::postEvent(m_Worker, new FocusReporterWorker::StateEvent(focused ? 1 : 0));
    }
}

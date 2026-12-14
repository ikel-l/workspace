#include "computerseeker.h"
#include "computermanager.h"
#include <QTimer>
#include <QtDebug>

// In tunnel mode the host is reached through local ports that the launcher has just
// opened. The first request can arrive before the tunnel is able to carry it, so it is
// repeated until the seek timeout instead of failing the whole launch.
#define TUNNEL_RETRY_INTERVAL_MS 1000

ComputerSeeker::ComputerSeeker(ComputerManager *manager, QString computerName, QObject *parent)
    : QObject(parent), m_ComputerManager(manager), m_ComputerName(computerName),
      m_TunnelMode(computerName == QStringLiteral("127.0.0.1") &&
                   !qgetenv("GORIZONTVS_PROFILE_DIR").isEmpty()),
      m_TimeoutTimer(new QTimer(this)),
      m_RetryTimer(new QTimer(this)),
      m_Attempt(0)
{
    // If we know this computer, send a WOL packet to wake it up in case it is asleep.
    if (!m_TunnelMode) {
        for (NvComputer *computer : m_ComputerManager->getComputers()) {
            if (matchComputer(computer)) {
                computer->wake();
            }
        }
    }

    m_TimeoutTimer->setSingleShot(true);
    connect(m_TimeoutTimer, &QTimer::timeout,
            this, &ComputerSeeker::onTimeout);
    connect(m_ComputerManager, &ComputerManager::computerStateChanged,
            this, &ComputerSeeker::onComputerUpdated);

    m_RetryTimer->setSingleShot(true);
    m_RetryTimer->setInterval(TUNNEL_RETRY_INTERVAL_MS);
    connect(m_RetryTimer, &QTimer::timeout,
            this, &ComputerSeeker::onRetry);
    if (m_TunnelMode) {
        // There is no polling in tunnel mode, so nothing else repeats a failed request
        connect(m_ComputerManager, &ComputerManager::computerAddCompleted,
                this, &ComputerSeeker::onComputerAddCompleted);
    }
}

void ComputerSeeker::start(int timeout)
{
    m_TimeoutTimer->start(timeout);
    // Seek desired computer by both connecting to it directly (this may fail
    // if m_ComputerName is UUID, or the name that doesn't resolve to an IP
    // address) and by polling it using mDNS, hopefully one of these methods
    // would find the host
    m_Attempt = 1;
    m_ComputerManager->addNewHostManually(m_ComputerName);
    if (!m_TunnelMode) {
        m_ComputerManager->startPolling();
    }
}

void ComputerSeeker::onComputerAddCompleted(QVariant success, QVariant)
{
    if (success.toBool() || !m_TimeoutTimer->isActive() || m_RetryTimer->isActive()) {
        return;
    }

    qWarning() << "Host request" << m_Attempt << "through the tunnel failed, retrying in"
               << TUNNEL_RETRY_INTERVAL_MS << "ms";
    m_RetryTimer->start();
}

void ComputerSeeker::onRetry()
{
    if (!m_TimeoutTimer->isActive()) {
        return;
    }

    m_Attempt++;
    m_ComputerManager->addNewHostManually(m_ComputerName);
}

void ComputerSeeker::onComputerUpdated(NvComputer *computer)
{
    if (!m_TimeoutTimer->isActive()) {
        return;
    }
    if (matchComputer(computer) && isOnline(computer)) {
        if (m_TunnelMode) {
            if (computer->pairState == NvComputer::PS_PAIRED) {
                // Keep application-list updates on the same forwarded endpoint.
                m_ComputerManager->startPollingTunnelHost(computer);
            }
        } else {
            m_ComputerManager->stopPollingAsync();
        }
        m_TimeoutTimer->stop();
        m_RetryTimer->stop();
        if (m_Attempt > 1) {
            qInfo() << "Host answered through the tunnel on attempt" << m_Attempt;
        }
        emit computerFound(computer);
    }
}

bool ComputerSeeker::matchComputer(NvComputer *computer) const
{
    if (m_TunnelMode) {
        return computer->activeAddress.address() == m_ComputerName;
    }

    QString value = m_ComputerName.toLower();

    if (computer->name.toLower() == value || computer->uuid.toLower() == value) {
        return true;
    }

    for (const NvAddress& addr : computer->uniqueAddresses()) {
        if (addr.address().toLower() == value || addr.toString().toLower() == value) {
            return true;
        }
    }

    return false;
}

bool ComputerSeeker::isOnline(NvComputer *computer) const
{
    return computer->state == NvComputer::CS_ONLINE;
}

void ComputerSeeker::onTimeout()
{
    m_TimeoutTimer->stop();
    m_RetryTimer->stop();
    if (!m_TunnelMode) {
        m_ComputerManager->stopPollingAsync();
    }
    else {
        qWarning() << "Host did not answer through the tunnel after" << m_Attempt << "attempt(s)";
    }
    emit errorTimeout();
}

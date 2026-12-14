#pragma once

// Diagnostics of a launch started by the GorizontVS client.
//
// The Broker gives every launch a short ID and the VDI client passes it here in the
// GORIZONTVS_LAUNCH_ID environment variable. The ID is written to the log, so the log of
// this program can be matched with the logs of the Broker, the tunnel server and the host.
//
// In the "stream" command there is nobody to show an error to: the program is started by
// the VDI client without a console. So the reason of a failure is returned as the exit
// code and the VDI client shows it to the user. The codes are a contract with the VDI
// client (STREAM_CLIENT_FAILURES in src/transport/executor.py): do not renumber them.

#include <QByteArray>
#include <QDebug>
#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QtGlobal>

namespace LaunchDiag
{

enum Failure {
    None = 0,
    Other = 70,             // SUN-P00: anything not listed below
    HostNotReached = 71,    // SUN-P01: no answer from the host (through the tunnel)
    NotAuthorized = 72,     // SUN-P02: the host does not accept the certificate of this launch
    AppNotFound = 73,       // SUN-P03: the host has no application with the requested name
    HostBusy = 74,          // SUN-P04: another application is running on the host
    StageFailed = 75,       // SUN-P05: the stream could not be started
    StreamFailed = 76,      // SUN-P06: the session reported an error, before or during the stream
};

namespace Detail
{

inline QMutex& mutex()
{
    static QMutex s_Mutex;
    return s_Mutex;
}

inline int& failure()
{
    static int s_Failure = None;
    return s_Failure;
}

}

// The ID of this launch or an empty string when the program was not started by the VDI client.
// Only short IDs made of letters, digits, '-' and '_' are accepted: the value comes from
// outside and goes to the log.
inline QString launchId()
{
    QByteArray value = qgetenv("GORIZONTVS_LAUNCH_ID");
    if (value.isEmpty() || value.size() > 32) {
        return QString();
    }

    for (char c : value) {
        bool allowed = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                       (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        if (!allowed) {
            return QString();
        }
    }

    return QString::fromLatin1(value);
}

inline const char* codeName(int failure)
{
    switch (failure) {
    case HostNotReached: return "SUN-P01";
    case NotAuthorized:  return "SUN-P02";
    case AppNotFound:    return "SUN-P03";
    case HostBusy:       return "SUN-P04";
    case StageFailed:    return "SUN-P05";
    case StreamFailed:   return "SUN-P06";
    default:             return "SUN-P00";
    }
}

// Remembers why the launch has failed. The first reason wins: what follows is usually its
// consequence. Can be called from any thread.
inline void report(Failure failure, const QString& message)
{
    bool first;
    {
        QMutexLocker locker(&Detail::mutex());
        first = Detail::failure() == None;
        if (first) {
            Detail::failure() = failure;
        }
    }

    QString id = launchId();
    qCritical().noquote() << "GorizontVS launch" << (id.isEmpty() ? QStringLiteral("-") : id)
                          << (first ? "failed:" : "also failed:")
                          << codeName(failure) << message;
}

// The exit code to return instead of the usual one, 0 when no failure was reported
inline int exitCode()
{
    QMutexLocker locker(&Detail::mutex());
    return Detail::failure();
}

}

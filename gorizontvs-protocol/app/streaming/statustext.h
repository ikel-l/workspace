#pragma once

#include <QMutex>
#include <QString>

namespace Overlay {
class OverlayManager;
}

// The text in the corner of the stream. Two things are said there: the warning about the
// connection, for as long as it is bad, and for a few seconds what the user has just done.
// The second goes over the first and gives the place back when it is taken away.
//
// Any thread may call.
class StatusText
{
public:
    explicit StatusText(Overlay::OverlayManager* overlays);

    // Empty: there is none
    void setWarning(const QString& text);
    void setNotice(const QString& text);

    // What is shown now, empty when nothing is
    QString shown();

private:
    StatusText(const StatusText&) = delete;
    StatusText& operator=(const StatusText&) = delete;

    void show();

    Overlay::OverlayManager* m_Overlays;
    QMutex m_Lock;
    QString m_Warning;
    QString m_Notice;
    QString m_Shown;
};

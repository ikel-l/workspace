#include "statustext.h"

#include "streaming/video/overlaymanager.h"

#include <QMutexLocker>

StatusText::StatusText(Overlay::OverlayManager* overlays)
    : m_Overlays(overlays)
{
}

void StatusText::setWarning(const QString& text)
{
    QMutexLocker locker(&m_Lock);
    m_Warning = text;
    show();
}

void StatusText::setNotice(const QString& text)
{
    QMutexLocker locker(&m_Lock);
    m_Notice = text;
    show();
}

QString StatusText::shown()
{
    QMutexLocker locker(&m_Lock);
    return m_Shown;
}

// With the lock held
void StatusText::show()
{
    QString text = m_Notice.isEmpty() ? m_Warning : m_Notice;
    if (text == m_Shown) {
        return;
    }
    m_Shown = text;

    if (text.isEmpty()) {
        m_Overlays->setOverlayState(Overlay::OverlayStatusUpdate, false);
    }
    else {
        m_Overlays->updateOverlayText(Overlay::OverlayStatusUpdate, text.toUtf8().constData());
        m_Overlays->setOverlayState(Overlay::OverlayStatusUpdate, true);
    }
}

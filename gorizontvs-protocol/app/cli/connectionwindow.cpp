#include "connectionwindow.h"

#include <QCloseEvent>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QShortcut>
#include <QSvgRenderer>
#include <QTimer>
#include <QVBoxLayout>

namespace {

class Spinner : public QWidget
{
public:
    explicit Spinner(QWidget* parent)
        : QWidget(parent)
    {
        setFixedSize(40, 40);
        m_Elapsed.start();
        connect(&m_Timer, &QTimer::timeout, this, QOverload<>::of(&QWidget::update));
    }

protected:
    void showEvent(QShowEvent*) override { m_Timer.start(16); }
    void hideEvent(QHideEvent*) override { m_Timer.stop(); }

    void paintEvent(QPaintEvent*) override
    {
        constexpr int rotationMs = 900;
        const int angle = int(m_Elapsed.elapsed() % rotationMs) * (360 * 16) / rotationMs;

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#00b4d8"), 4, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(QRectF(rect()).adjusted(3, 3, -3, -3), 90 * 16 - angle, 162 * 16);
    }

private:
    QTimer m_Timer;
    QElapsedTimer m_Elapsed;
};

class BrandLogo : public QWidget
{
public:
    explicit BrandLogo(QWidget* parent)
        : QWidget(parent),
          m_Logo(QStringLiteral(":/res/gorizontvs-logo.svg"))
    {
        setFixedSize(53, 56);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        m_Logo.render(&painter);
    }

private:
    QSvgRenderer m_Logo;
};

}

ConnectionWindow::ConnectionWindow(bool russian)
{
    setWindowTitle(russian ? QStringLiteral("Горизонт ВС") : QStringLiteral("Gorizont VS"));
    setObjectName(QStringLiteral("connectionWindow"));
    resize(640, 420);
    setMinimumSize(300, 290);
    setStyleSheet(QStringLiteral(R"(
        #connectionWindow { background: #0f172a; }
        QLabel { color: #f1f5f9; }
        QPushButton {
            color: #f1f5f9;
            background: #1e293b;
            border: 1px solid #334155;
            border-radius: 9px;
            padding: 0 18px;
        }
        QPushButton:hover { background: #273449; }
        QPushButton:focus { border-color: #2fb2d6; }
        QPushButton:pressed { background: #1a3a4a; }
    )"));

    QFont textFont = font();
    const int fontId = QFontDatabase::addApplicationFont(QStringLiteral(":/data/Montserrat-Medium.ttf"));
    const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
    if (!families.isEmpty()) {
        textFont.setFamily(families.first());
    }
    textFont.setPixelSize(15);
    textFont.setWeight(QFont::Medium);

    auto label = new QLabel(russian ? QStringLiteral("Подключение…")
                                   : QStringLiteral("Connecting…"), this);
    label->setFont(textFont);
    auto cancel = new QPushButton(russian ? QStringLiteral("Отмена")
                                          : QStringLiteral("Cancel"), this);
    textFont.setWeight(QFont::DemiBold);
    cancel->setFont(textFont);
    cancel->setFixedHeight(44);
    connect(cancel, &QPushButton::clicked, this, &ConnectionWindow::cancelRequested);
    auto escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escape, &QShortcut::activated, this, &ConnectionWindow::cancelRequested);

    auto layout = new QVBoxLayout(this);
    layout->setSpacing(0);
    layout->addStretch();
    layout->addWidget(new BrandLogo(this), 0, Qt::AlignHCenter);
    layout->addSpacing(32);
    layout->addWidget(new Spinner(this), 0, Qt::AlignHCenter);
    layout->addSpacing(20);
    layout->addWidget(label, 0, Qt::AlignHCenter);
    layout->addSpacing(26);
    layout->addWidget(cancel, 0, Qt::AlignHCenter);
    layout->addStretch();
}

void ConnectionWindow::closeEvent(QCloseEvent* event)
{
    event->ignore();
    emit cancelRequested();
}

#pragma once

#include <QWidget>

class QCloseEvent;

class ConnectionWindow : public QWidget
{
    Q_OBJECT

public:
    explicit ConnectionWindow(bool russian);

signals:
    void cancelRequested();

protected:
    void closeEvent(QCloseEvent* event) override;
};

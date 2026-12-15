#pragma once

#include <QObject>
#include <QPointer>
#include <QMenu>
#include <QSystemTrayIcon>

class QWindow;

class TrayController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    explicit TrayController(QObject* parent = nullptr);
    void attachWindow(QWindow* window);

    bool available() const;
    Q_INVOKABLE void hideToTray();
    Q_INVOKABLE void restoreWindow();

private:
    QPointer<QWindow> window_;
    QMenu trayMenu_;
    QSystemTrayIcon trayIcon_;
};

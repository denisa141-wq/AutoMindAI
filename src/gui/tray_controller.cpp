#include "tray_controller.hpp"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QStyle>
#include <QWindow>

TrayController::TrayController(QObject* parent)
    : QObject(parent) {
    trayIcon_.setIcon(QApplication::style()->standardIcon(QStyle::SP_ComputerIcon));
    trayIcon_.setToolTip(QStringLiteral("AutoMindAI"));

    auto* menu = new QMenu(this);
    auto* restoreAction = menu->addAction(QStringLiteral("Открыть AutoMindAI"));
    QObject::connect(restoreAction, &QAction::triggered,
                     this, &TrayController::restoreWindow);
    menu->addSeparator();
    auto* quitAction = menu->addAction(QStringLiteral("Полностью закрыть"));
    QObject::connect(quitAction, &QAction::triggered,
                     qApp, &QCoreApplication::quit);
    trayIcon_.setContextMenu(menu);

    QObject::connect(&trayIcon_, &QSystemTrayIcon::activated, this,
        [this](QSystemTrayIcon::ActivationReason reason) {
            if (reason == QSystemTrayIcon::Trigger ||
                reason == QSystemTrayIcon::DoubleClick) {
                restoreWindow();
            }
        });

    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        trayIcon_.show();
    }
}

void TrayController::attachWindow(QWindow* window) {
    window_ = window;
}

bool TrayController::available() const {
    return QSystemTrayIcon::isSystemTrayAvailable();
}

void TrayController::hideToTray() {
    if (window_ && available()) {
        window_->hide();
    }
}

void TrayController::restoreWindow() {
    if (!window_) return;
    window_->show();
    window_->raise();
    window_->requestActivate();
}

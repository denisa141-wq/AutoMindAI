#pragma once

#include "companion_server.hpp"

#include <QObject>
#include <QProcess>
#include <QTimer>

namespace automind::companion {

class CompanionProcessManager final : public QObject {
    Q_OBJECT
public:
    explicit CompanionProcessManager(QObject* parent = nullptr);
    [[nodiscard]] bool start(const QString& executable,
                             const QStringList& arguments = {},
                             QString* error = nullptr);
    void stop();
    [[nodiscard]] bool isRunning() const;
    [[nodiscard]] bool isConnected() const;

signals:
    void ready();
    void stopped();
    void failed(const QString& reason);
    void healthMessage(const QJsonObject& payload);

private:
    void failAndStop(const QString& reason);

    CompanionServer server_;
    QProcess process_;
    QTimer startupTimer_;
    QTimer authenticationTimer_;
    QString sessionId_;
    QString token_;
};

} // namespace automind::companion

#pragma once

#include "companion_protocol.hpp"

#include <QObject>
#include <QPointer>
#include <QWebSocketServer>
#include <QWebSocket>

namespace automind::companion {

class CompanionServer final : public QObject {
    Q_OBJECT
public:
    explicit CompanionServer(QObject* parent = nullptr);
    ~CompanionServer() override;

    [[nodiscard]] bool start(const QString& sessionId, const QString& token,
                             QString* error = nullptr);
    void stop();
    [[nodiscard]] quint16 port() const;
    [[nodiscard]] bool isAuthenticated() const;
    [[nodiscard]] bool send(const Message& message, QString* error = nullptr);

signals:
    void authenticated();
    void messageReceived(const automind::companion::Message& message);
    void connectionClosed();
    void protocolError(const QString& error);

private slots:
    void acceptConnections();

private:
    void handleTextMessage(const QString& text);
    void rejectClient(const QString& reason);

    QWebSocketServer server_;
    QPointer<QWebSocket> socket_;
    QString sessionId_;
    QByteArray token_;
    quint64 lastSequence_{0};
    bool authenticated_{false};
};

} // namespace automind::companion

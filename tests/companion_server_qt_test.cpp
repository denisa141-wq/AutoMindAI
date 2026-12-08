#include "companion_server.hpp"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QWebSocket>
#include <QUrl>

#include <cassert>
#include <iostream>

using namespace automind::companion;

static bool waitFor(QEventLoop& loop, int timeoutMs = 2000) {
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    loop.exec();
    return true;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CompanionServer server;
    const QString session = QStringLiteral("integration-session");
    const QString token = QString(64, QLatin1Char('a'));
    QString error;
    assert(server.start(session, token, &error));
    assert(server.port() != 0);
    assert(!server.isAuthenticated());

    QWebSocket client;
    bool authAckReceived = false;
    QEventLoop authAckLoop;
    QObject::connect(&client, &QWebSocket::textMessageReceived, &authAckLoop,
                     [&](const QString& text) {
        const auto ack = QJsonDocument::fromJson(text.toUtf8()).object();
        authAckReceived = ack.value(QStringLiteral("type")).toString() ==
                              QStringLiteral("auth.accepted") &&
                          ack.value(QStringLiteral("session_id")).toString() == session;
        if (authAckReceived) authAckLoop.quit();
    });
    QEventLoop authenticatedLoop;
    QObject::connect(&server, &CompanionServer::authenticated,
                     &authenticatedLoop, &QEventLoop::quit);
    client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port())));
    QObject::connect(&client, &QWebSocket::connected, &client, [&] {
        QJsonObject auth{{QStringLiteral("type"), QStringLiteral("auth")},
                         {QStringLiteral("token"), token}};
        client.sendTextMessage(QString::fromUtf8(
            QJsonDocument(auth).toJson(QJsonDocument::Compact)));
    });
    waitFor(authenticatedLoop);
    assert(server.isAuthenticated());
    waitFor(authAckLoop);
    assert(authAckReceived);

    bool received = false;
    QEventLoop messageLoop;
    QObject::connect(&server, &CompanionServer::messageReceived,
                     &messageLoop, [&](const Message& message) {
        received = message.type == QStringLiteral("companion.ready") &&
                   message.sequence == 1 && message.session_id == session;
        messageLoop.quit();
    });
    Message ready;
    ready.type = QStringLiteral("companion.ready");
    ready.session_id = session;
    ready.sequence = 1;
    const QByteArray readyBytes = encode(ready, &error);
    assert(!readyBytes.isEmpty());
    client.sendTextMessage(QString::fromUtf8(readyBytes));
    waitFor(messageLoop);
    assert(received);

    bool rejected = false;
    QEventLoop rejectionLoop;
    QObject::connect(&server, &CompanionServer::protocolError,
                     &rejectionLoop, [&](const QString&) {
        rejected = true;
        rejectionLoop.quit();
    });
    Message duplicate = ready;
    duplicate.sequence = 1;
    client.sendTextMessage(QString::fromUtf8(encode(duplicate)));
    waitFor(rejectionLoop);
    assert(rejected);

    // A disconnected companion can re-authenticate during the same host session.
    QEventLoop disconnectedLoop;
    QObject::connect(&client, &QWebSocket::disconnected,
                     &disconnectedLoop, &QEventLoop::quit);
    waitFor(disconnectedLoop);
    QEventLoop reauthenticatedLoop;
    QObject::connect(&server, &CompanionServer::authenticated,
                     &reauthenticatedLoop, &QEventLoop::quit);
    client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port())));
    waitFor(reauthenticatedLoop);
    assert(server.isAuthenticated());

    client.close();
    server.stop();
    std::cout << "Companion WebSocket integration tests passed\n";
    return 0;
}

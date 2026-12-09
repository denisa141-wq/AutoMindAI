#include "companion_server.hpp"

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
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

    // Exercise the host-to-companion avatar.state path with all eight
    // normalized emotion channels and verify the exact v1 envelope.
    QJsonObject emotion{
        {QStringLiteral("joy"), 0.8},
        {QStringLiteral("sadness"), 0.0},
        {QStringLiteral("surprise"), 0.1},
        {QStringLiteral("empathy"), 0.5},
        {QStringLiteral("interest"), 0.7},
        {QStringLiteral("fatigue"), 0.0},
        {QStringLiteral("motivation"), 0.6},
        {QStringLiteral("curiosity"), 0.9}
    };
    Message avatarState;
    avatarState.type = QStringLiteral("avatar.state");
    avatarState.session_id = session;
    avatarState.sequence = 1;
    avatarState.payload.insert(QStringLiteral("emotion"), emotion);

    bool avatarStateReceived = false;
    QEventLoop avatarStateLoop;
    QObject::connect(&client, &QWebSocket::textMessageReceived, &avatarStateLoop,
                     [&](const QString& text) {
        const auto envelope = QJsonDocument::fromJson(text.toUtf8()).object();
        const auto payload = envelope.value(QStringLiteral("payload")).toObject();
        const auto receivedEmotion = payload.value(QStringLiteral("emotion")).toObject();
        avatarStateReceived =
            envelope.value(QStringLiteral("protocol")).toInt() == 1 &&
            envelope.value(QStringLiteral("type")).toString() == QStringLiteral("avatar.state") &&
            envelope.value(QStringLiteral("session_id")).toString() == session &&
            envelope.value(QStringLiteral("sequence")).toInt() == 1 &&
            receivedEmotion.size() == 8 &&
            qFuzzyCompare(receivedEmotion.value(QStringLiteral("joy")).toDouble(), 0.8) &&
            qFuzzyCompare(receivedEmotion.value(QStringLiteral("curiosity")).toDouble(), 0.9);
        if (avatarStateReceived) avatarStateLoop.quit();
    });
    assert(server.send(avatarState, &error));
    waitFor(avatarStateLoop);
    assert(avatarStateReceived);

    // Verify that the authenticated host can send timestamped viseme batches.
    Message speechVisemes;
    speechVisemes.type = QStringLiteral("speech.visemes");
    speechVisemes.session_id = session;
    speechVisemes.sequence = 2;
    speechVisemes.payload = QJsonObject{
        {QStringLiteral("turn_id"), QStringLiteral("speech-turn-1")},
        {QStringLiteral("events"), QJsonArray{
            QJsonObject{{QStringLiteral("offset_ms"), 0},
                        {QStringLiteral("duration_ms"), 100},
                        {QStringLiteral("viseme"), QStringLiteral("PP")},
                        {QStringLiteral("weight"), 1.0}}
        }}
    };
    bool speechVisemesReceived = false;
    QEventLoop speechVisemesLoop;
    QObject::connect(&client, &QWebSocket::textMessageReceived, &speechVisemesLoop,
                     [&](const QString& text) {
        const auto envelope = QJsonDocument::fromJson(text.toUtf8()).object();
        const auto payload = envelope.value(QStringLiteral("payload")).toObject();
        const auto events = payload.value(QStringLiteral("events")).toArray();
        speechVisemesReceived =
            envelope.value(QStringLiteral("type")).toString() == QStringLiteral("speech.visemes") &&
            payload.value(QStringLiteral("turn_id")).toString() == QStringLiteral("speech-turn-1") &&
            events.size() == 1 &&
            events.first().toObject().value(QStringLiteral("viseme")).toString() == QStringLiteral("PP");
        if (speechVisemesReceived) speechVisemesLoop.quit();
    });
    assert(server.send(speechVisemes, &error));
    waitFor(speechVisemesLoop);
    assert(speechVisemesReceived);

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

    // Sequence numbers remain monotonic across a transport reconnect within
    // the same host session; the host must accept sequence 2 after sequence 1.
    bool postReconnectMessageReceived = false;
    QEventLoop postReconnectLoop;
    QObject::connect(&server, &CompanionServer::messageReceived,
                     &postReconnectLoop, [&](const Message& message) {
        postReconnectMessageReceived =
            message.type == QStringLiteral("companion.ready") &&
            message.sequence == 2 && message.session_id == session;
        if (postReconnectMessageReceived) postReconnectLoop.quit();
    });
    Message readyAfterReconnect = ready;
    readyAfterReconnect.sequence = 2;
    client.sendTextMessage(QString::fromUtf8(encode(readyAfterReconnect)));
    waitFor(postReconnectLoop);
    assert(postReconnectMessageReceived);

    client.close();
    server.stop();
    std::cout << "Companion WebSocket integration tests passed\n";
    return 0;
}

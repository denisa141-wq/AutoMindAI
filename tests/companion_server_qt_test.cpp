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

    // Exercise a complete speech turn: one start event, two ordered
    // viseme batches sharing a turn id, and one end event.
    const QString speechTurnId = QStringLiteral("speech-turn-1");
    auto waitForHostEvent = [&](const QString& expectedType, int expectedSequence,
                                int expectedBatchIndex) {
        bool eventReceived = false;
        QEventLoop eventLoop;
        const auto connection = QObject::connect(
            &client, &QWebSocket::textMessageReceived, &eventLoop,
            [&](const QString& text) {
                const auto envelope = QJsonDocument::fromJson(text.toUtf8()).object();
                const auto payload = envelope.value(QStringLiteral("payload")).toObject();
                bool matches =
                    envelope.value(QStringLiteral("type")).toString() == expectedType &&
                    envelope.value(QStringLiteral("session_id")).toString() == session &&
                    envelope.value(QStringLiteral("sequence")).toInt() == expectedSequence &&
                    payload.value(QStringLiteral("turn_id")).toString() == speechTurnId;
                if (expectedBatchIndex >= 0) {
                    matches = matches &&
                        payload.value(QStringLiteral("batch_index")).toInt() == expectedBatchIndex &&
                        payload.value(QStringLiteral("batch_count")).toInt() == 2 &&
                        payload.value(QStringLiteral("events")).toArray().size() == 1;
                }
                if (matches) {
                    eventReceived = true;
                    eventLoop.quit();
                }
            });
        waitFor(eventLoop);
        QObject::disconnect(connection);
        assert(eventReceived);
    };

    Message speechStarted;
    speechStarted.type = QStringLiteral("speech.started");
    speechStarted.session_id = session;
    speechStarted.sequence = 2;
    speechStarted.payload.insert(QStringLiteral("turn_id"), speechTurnId);
    assert(server.send(speechStarted, &error));
    waitForHostEvent(QStringLiteral("speech.started"), 2, -1);

    for (int batchIndex = 0; batchIndex < 2; ++batchIndex) {
        Message speechVisemes;
        speechVisemes.type = QStringLiteral("speech.visemes");
        speechVisemes.session_id = session;
        speechVisemes.sequence = 3 + batchIndex;
        speechVisemes.payload = QJsonObject{
            {QStringLiteral("turn_id"), speechTurnId},
            {QStringLiteral("batch_index"), batchIndex},
            {QStringLiteral("batch_count"), 2},
            {QStringLiteral("events"), QJsonArray{
                QJsonObject{
                    {QStringLiteral("offset_ms"), batchIndex * 100},
                    {QStringLiteral("duration_ms"), 100},
                    {QStringLiteral("viseme"), batchIndex == 0
                        ? QStringLiteral("PP") : QStringLiteral("aa")},
                    {QStringLiteral("weight"), 1.0}
                }
            }}
        };
        assert(server.send(speechVisemes, &error));
        waitForHostEvent(QStringLiteral("speech.visemes"), 3 + batchIndex, batchIndex);
    }

    Message speechEnded;
    speechEnded.type = QStringLiteral("speech.ended");
    speechEnded.session_id = session;
    speechEnded.sequence = 5;
    speechEnded.payload.insert(QStringLiteral("turn_id"), speechTurnId);
    assert(server.send(speechEnded, &error));
    waitForHostEvent(QStringLiteral("speech.ended"), 5, -1);

    Message quality;
    quality.type = QStringLiteral("avatar.quality.recommendation");
    quality.session_id = session;
    quality.sequence = 6;
    quality.payload = QJsonObject{
        {QStringLiteral("policy_version"), 1},
        {QStringLiteral("tier"), QStringLiteral("Balanced")},
        {QStringLiteral("screen_percentage"), 80},
        {QStringLiteral("texture_pool_mb"), 1024},
        {QStringLiteral("shadow_quality"), 1},
        {QStringLiteral("effects_quality"), 1},
        {QStringLiteral("animation_update_hz"), 20},
        {QStringLiteral("hair_quality"), QStringLiteral("cards")},
        {QStringLiteral("enable_post_processing"), true},
        {QStringLiteral("enable_three_dimensional_avatar"), true},
        {QStringLiteral("apply_changes"), true},
        {QStringLiteral("safety_limited"), false}
    };
    bool qualityReceived = false;
    QEventLoop qualityLoop;
    QObject::connect(&client, &QWebSocket::textMessageReceived, &qualityLoop,
                     [&](const QString& text) {
        const auto envelope = QJsonDocument::fromJson(text.toUtf8()).object();
        const auto payload = envelope.value(QStringLiteral("payload")).toObject();
        qualityReceived =
            envelope.value(QStringLiteral("type")).toString() ==
                QStringLiteral("avatar.quality.recommendation") &&
            envelope.value(QStringLiteral("sequence")).toInt() == 6 &&
            payload.value(QStringLiteral("policy_version")).toInt() == 1 &&
            payload.value(QStringLiteral("screen_percentage")).toInt() == 80 &&
            payload.value(QStringLiteral("hair_quality")).toString() == QStringLiteral("cards");
        if (qualityReceived) qualityLoop.quit();
    });
    assert(server.send(quality, &error));
    waitFor(qualityLoop);
    assert(qualityReceived);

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

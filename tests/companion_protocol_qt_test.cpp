#include "companion_protocol.hpp"

#include <QCoreApplication>
#include <QJsonArray>

#include <cassert>
#include <iostream>

using automind::companion::Message;

static QJsonObject validEmotion() {
    QJsonObject emotion;
    emotion.insert("joy", 0.0);
    emotion.insert("sadness", 0.0);
    emotion.insert("surprise", 0.1);
    emotion.insert("empathy", 0.2);
    emotion.insert("interest", 0.7);
    emotion.insert("fatigue", 0.0);
    emotion.insert("motivation", 0.0);
    emotion.insert("curiosity", 0.3);
    return emotion;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    Message message;
    message.type = QStringLiteral("avatar.state");
    message.session_id = QStringLiteral("test-session");
    message.sequence = 1;
    message.payload.insert(QStringLiteral("emotion"), validEmotion());

    QString error;
    const QByteArray encoded = automind::companion::encode(message, &error);
    assert(!encoded.isEmpty() && error.isEmpty());
    const auto decoded = automind::companion::decode(encoded);
    assert(decoded.success);
    assert(decoded.message.type == message.type);
    assert(decoded.message.sequence == 1);

    auto invalidEmotion = validEmotion();
    invalidEmotion.insert(QStringLiteral("joy"), 1.5);
    message.payload.insert(QStringLiteral("emotion"), invalidEmotion);
    assert(automind::companion::encode(message, &error).isEmpty());

    message.payload.insert(QStringLiteral("emotion"), validEmotion());
    message.type = QStringLiteral("ecu.write");
    assert(automind::companion::encode(message, &error).isEmpty());

    message.type = QStringLiteral("avatar.state");
    message.payload = QJsonObject{};
    assert(automind::companion::encode(message, &error).isEmpty());

    message.payload.insert(QStringLiteral("emotion"), validEmotion());
    message.sequence = 0;
    assert(automind::companion::encode(message, &error).isEmpty());

    message.sequence = 9007199254740992ULL;
    assert(automind::companion::encode(message, &error).isEmpty());

    assert(!automind::companion::decode(QByteArray("{broken")).success);
    QByteArray unsupported = encoded;
    unsupported.replace("\"protocol\":1", "\"protocol\":99");
    assert(!automind::companion::decode(unsupported).success);
    assert(!automind::companion::decode(QByteArray(automind::companion::kMaxMessageBytes + 1, 'x')).success);

    message.type = QStringLiteral("speech.visemes");
    message.sequence = 2;
    message.payload = QJsonObject{
        {QStringLiteral("turn_id"), QStringLiteral("turn-1")},
        {QStringLiteral("events"), QJsonArray{
            QJsonObject{{QStringLiteral("offset_ms"), 0},
                        {QStringLiteral("duration_ms"), 90},
                        {QStringLiteral("viseme"), QStringLiteral("PP")},
                        {QStringLiteral("weight"), 1.0}},
            QJsonObject{{QStringLiteral("offset_ms"), 90},
                        {QStringLiteral("duration_ms"), 120},
                        {QStringLiteral("viseme"), QStringLiteral("aa")},
                        {QStringLiteral("weight"), 0.8}}
        }}
    };
    const QByteArray visemeBytes = automind::companion::encode(message, &error);
    assert(!visemeBytes.isEmpty() && error.isEmpty());
    const auto visemeDecoded = automind::companion::decode(visemeBytes);
    assert(visemeDecoded.success);
    assert(visemeDecoded.message.type == QStringLiteral("speech.visemes"));

    // Optional indexed batches remain backward-compatible with legacy single
    // packets, while malformed or out-of-range batch metadata is rejected.
    message.payload.insert(QStringLiteral("batch_index"), 0);
    message.payload.insert(QStringLiteral("batch_count"), 2);
    assert(!automind::companion::encode(message, &error).isEmpty());
    message.payload.insert(QStringLiteral("batch_index"), 2);
    assert(automind::companion::encode(message, &error).isEmpty());
    message.payload.insert(QStringLiteral("batch_index"), 0);
    message.payload.remove(QStringLiteral("batch_count"));
    assert(automind::companion::encode(message, &error).isEmpty());
    message.payload.remove(QStringLiteral("batch_index"));
    message.payload.insert(QStringLiteral("batch_count"), 2);

    message.payload.insert(QStringLiteral("events"), QJsonArray{
        QJsonObject{{QStringLiteral("offset_ms"), -1},
                    {QStringLiteral("duration_ms"), 90},
                    {QStringLiteral("viseme"), QStringLiteral("PP")},
                    {QStringLiteral("weight"), 1.0}}
    });
    assert(automind::companion::encode(message, &error).isEmpty());

    std::cout << "Companion protocol tests passed\n";
    return 0;
}

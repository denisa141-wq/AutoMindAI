#include "companion_protocol.hpp"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>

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

    // Optional gaze state is backward-compatible and has strict anatomical bounds.
    const QJsonObject validGaze{
        {QStringLiteral("left_yaw_deg"), -12.0},
        {QStringLiteral("left_pitch_deg"), 4.0},
        {QStringLiteral("right_yaw_deg"), -11.0},
        {QStringLiteral("right_pitch_deg"), 4.5},
        {QStringLiteral("blink_left"), 0.1},
        {QStringLiteral("blink_right"), 0.0},
        {QStringLiteral("ambient_luminance"), 0.65}
    };
    message.payload.insert(QStringLiteral("gaze"), validGaze);
    const QByteArray gazeBytes = automind::companion::encode(message, &error);
    assert(!gazeBytes.isEmpty() && error.isEmpty());
    assert(automind::companion::decode(gazeBytes).success);

    // MHR expression frames are a fixed 72-value, normalized host-to-avatar contract.
    Message mhr;
    mhr.type = QStringLiteral("avatar.mhr.expression");
    mhr.session_id = QStringLiteral("test-session");
    mhr.sequence = 5;
    QJsonArray coefficients;
    for (int index = 0; index < 72; ++index) coefficients.append(index / 71.0);
    mhr.payload.insert(QStringLiteral("coefficients"), coefficients);
    const QByteArray mhrBytes = automind::companion::encode(mhr, &error);
    assert(!mhrBytes.isEmpty() && error.isEmpty());
    const auto mhrDecoded = automind::companion::decode(mhrBytes);
    assert(mhrDecoded.success);
    assert(mhrDecoded.message.payload.value(QStringLiteral("coefficients")).toArray().size() == 72);

    auto invalidCoefficients = coefficients;
    invalidCoefficients.removeLast();
    mhr.payload.insert(QStringLiteral("coefficients"), invalidCoefficients);
    assert(automind::companion::encode(mhr, &error).isEmpty());
    invalidCoefficients = coefficients;
    invalidCoefficients.replace(17, QJsonValue(QStringLiteral("0.5")));
    mhr.payload.insert(QStringLiteral("coefficients"), invalidCoefficients);
    assert(automind::companion::encode(mhr, &error).isEmpty());
    invalidCoefficients = coefficients;
    invalidCoefficients.replace(17, QJsonValue(1.01));
    mhr.payload.insert(QStringLiteral("coefficients"), invalidCoefficients);
    assert(automind::companion::encode(mhr, &error).isEmpty());

    Message mhrCleared;
    mhrCleared.type = QStringLiteral("avatar.mhr.expression.cleared");
    mhrCleared.session_id = QStringLiteral("test-session");
    mhrCleared.sequence = 6;
    assert(!automind::companion::encode(mhrCleared, &error).isEmpty());
    mhrCleared.payload.insert(QStringLiteral("unexpected"), true);
    assert(automind::companion::encode(mhrCleared, &error).isEmpty());

    // Decode must enforce the same validation as encode, including atomic rejection.
    auto malformedRoot = QJsonDocument::fromJson(gazeBytes).object();
    auto malformedPayload = malformedRoot.value(QStringLiteral("payload")).toObject();
    auto malformedGaze = validGaze;
    malformedGaze.remove(QStringLiteral("right_pitch_deg"));
    malformedPayload.insert(QStringLiteral("gaze"), malformedGaze);
    malformedRoot.insert(QStringLiteral("payload"), malformedPayload);
    assert(!automind::companion::decode(QJsonDocument(malformedRoot).toJson(QJsonDocument::Compact)).success);

    malformedGaze = validGaze;
    malformedGaze.insert(QStringLiteral("blink_left"), QStringLiteral("0.2"));
    malformedPayload.insert(QStringLiteral("gaze"), malformedGaze);
    malformedRoot.insert(QStringLiteral("payload"), malformedPayload);
    assert(!automind::companion::decode(QJsonDocument(malformedRoot).toJson(QJsonDocument::Compact)).success);

    malformedGaze = validGaze;
    malformedGaze.insert(QStringLiteral("right_pitch_deg"), -15.1);
    malformedPayload.insert(QStringLiteral("gaze"), malformedGaze);
    malformedRoot.insert(QStringLiteral("payload"), malformedPayload);
    assert(!automind::companion::decode(QJsonDocument(malformedRoot).toJson(QJsonDocument::Compact)).success);

    auto invalidGaze = validGaze;
    invalidGaze.insert(QStringLiteral("left_yaw_deg"), 26.0);
    message.payload.insert(QStringLiteral("gaze"), invalidGaze);
    assert(automind::companion::encode(message, &error).isEmpty());
    invalidGaze = validGaze;
    invalidGaze.insert(QStringLiteral("blink_right"), -0.1);
    message.payload.insert(QStringLiteral("gaze"), invalidGaze);
    assert(automind::companion::encode(message, &error).isEmpty());
    invalidGaze = validGaze;
    invalidGaze.insert(QStringLiteral("ambient_luminance"), 1.1);
    message.payload.insert(QStringLiteral("gaze"), invalidGaze);
    assert(automind::companion::encode(message, &error).isEmpty());
    message.payload.insert(QStringLiteral("gaze"), validGaze);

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
                        {QStringLiteral("weight"), 0.8}},
            QJsonObject{{QStringLiteral("offset_ms"), 210},
                        {QStringLiteral("duration_ms"), 70},
                        {QStringLiteral("viseme"), QStringLiteral("RU_PALATAL")},
                        {QStringLiteral("weight"), 1.0}}
        }}
    };
    const QByteArray visemeBytes = automind::companion::encode(message, &error);
    assert(!visemeBytes.isEmpty() && error.isEmpty());
    const auto visemeDecoded = automind::companion::decode(visemeBytes);
    assert(visemeDecoded.success);
    assert(visemeDecoded.message.type == QStringLiteral("speech.visemes"));

    // A packet with ordered starts but overlapping active intervals is invalid.
    const QJsonArray validVisemeEvents = message.payload.value(QStringLiteral("events")).toArray();
    message.payload.insert(QStringLiteral("events"), QJsonArray{
        QJsonObject{{QStringLiteral("offset_ms"), 0},
                    {QStringLiteral("duration_ms"), 90},
                    {QStringLiteral("viseme"), QStringLiteral("PP")},
                    {QStringLiteral("weight"), 1.0}},
        QJsonObject{{QStringLiteral("offset_ms"), 80},
                    {QStringLiteral("duration_ms"), 50},
                    {QStringLiteral("viseme"), QStringLiteral("aa")},
                    {QStringLiteral("weight"), 0.8}}
    });
    assert(automind::companion::encode(message, &error).isEmpty());
    message.payload.insert(QStringLiteral("events"), validVisemeEvents);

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
    message.payload.remove(QStringLiteral("batch_count"));

    message.payload.insert(QStringLiteral("events"), QJsonArray{
        QJsonObject{{QStringLiteral("offset_ms"), -1},
                    {QStringLiteral("duration_ms"), 90},
                    {QStringLiteral("viseme"), QStringLiteral("PP")},
                    {QStringLiteral("weight"), 1.0}}
    });
    assert(automind::companion::encode(message, &error).isEmpty());

    // PCM transport accepts canonical Base64 chunks with exact byte counts.
    Message audio;
    audio.type = QStringLiteral("speech.audio");
    audio.session_id = QStringLiteral("test-session");
    audio.sequence = 4;
    audio.payload = QJsonObject{
        {QStringLiteral("turn_id"), QStringLiteral("turn-audio")},
        {QStringLiteral("encoding"), QStringLiteral("pcm_s16le")},
        {QStringLiteral("sample_rate"), 16000},
        {QStringLiteral("channels"), 1},
        {QStringLiteral("chunk_index"), 0},
        {QStringLiteral("chunk_count"), 1},
        {QStringLiteral("byte_count"), 4},
        {QStringLiteral("data"), QStringLiteral("AQIDBA==")}
    };
    const QByteArray audioBytes = automind::companion::encode(audio, &error);
    assert(!audioBytes.isEmpty() && error.isEmpty());
    const auto audioDecoded = automind::companion::decode(audioBytes);
    assert(audioDecoded.success);
    assert(audioDecoded.message.type == QStringLiteral("speech.audio"));

    audio.payload.insert(QStringLiteral("sample_rate"), 16000.5);
    assert(automind::companion::encode(audio, &error).isEmpty());
    audio.payload.insert(QStringLiteral("sample_rate"), 16000);
    audio.payload.insert(QStringLiteral("byte_count"), 3);
    assert(automind::companion::encode(audio, &error).isEmpty());
    audio.payload.insert(QStringLiteral("byte_count"), 4);
    audio.payload.insert(QStringLiteral("data"), QStringLiteral("AQID"));
    assert(automind::companion::encode(audio, &error).isEmpty());

    Message quality;
    quality.type = QStringLiteral("avatar.quality.recommendation");
    quality.session_id = QStringLiteral("test-session");
    quality.sequence = 3;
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
    const QByteArray qualityBytes = automind::companion::encode(quality, &error);
    assert(!qualityBytes.isEmpty() && error.isEmpty());
    const auto qualityDecoded = automind::companion::decode(qualityBytes);
    assert(qualityDecoded.success);
    assert(qualityDecoded.message.type == QStringLiteral("avatar.quality.recommendation"));

    quality.payload.insert(QStringLiteral("screen_percentage"), 140);
    assert(automind::companion::encode(quality, &error).isEmpty());
    quality.payload.insert(QStringLiteral("screen_percentage"), 80);
    quality.payload.insert(QStringLiteral("hair_quality"), QStringLiteral("unknown"));
    assert(automind::companion::encode(quality, &error).isEmpty());
    quality.payload.insert(QStringLiteral("hair_quality"), QStringLiteral("cards"));
    quality.payload.remove(QStringLiteral("apply_changes"));
    assert(automind::companion::encode(quality, &error).isEmpty());

    std::cout << "Companion protocol tests passed\n";
    return 0;
}

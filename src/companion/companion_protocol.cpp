#include "companion_protocol.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QStringList>

#include <cmath>
#include <limits>

namespace automind::companion {
namespace {

bool isKnownType(const QString& type) {
    return type == QStringLiteral("host.hello") ||
           type == QStringLiteral("avatar.state") ||
           type == QStringLiteral("avatar.mhr.expression") ||
           type == QStringLiteral("avatar.mhr.expression.cleared") ||
           type == QStringLiteral("avatar.quality.recommendation") ||
           type == QStringLiteral("speech.started") ||
           type == QStringLiteral("speech.audio") ||
           type == QStringLiteral("speech.visemes") ||
           type == QStringLiteral("speech.ended") ||
           type == QStringLiteral("host.shutdown") ||
           type == QStringLiteral("companion.ready") ||
           type == QStringLiteral("companion.health") ||
           type == QStringLiteral("companion.error") ||
           type == QStringLiteral("companion.closed");
}

bool validEmotionPayload(const QJsonObject& payload, QString* error) {
    if (!payload.contains(QStringLiteral("emotion"))) return true;
    const auto value = payload.value(QStringLiteral("emotion"));
    if (!value.isObject()) {
        if (error) *error = QStringLiteral("avatar.state emotion must be an object");
        return false;
    }

    const auto emotion = value.toObject();
    static const char* channels[] = {
        "joy", "sadness", "surprise", "empathy",
        "interest", "fatigue", "motivation", "curiosity"
    };
    for (const char* channel : channels) {
        const auto key = QString::fromLatin1(channel);
        if (!emotion.contains(key)) {
            if (error) *error = QStringLiteral("Missing emotion channel: ") + key;
            return false;
        }
        const auto component = emotion.value(key);
        if (!component.isDouble()) {
            if (error) *error = QStringLiteral("Emotion channel must be numeric: ") + key;
            return false;
        }
        const double number = component.toDouble();
        if (!std::isfinite(number) || number < 0.0 || number > 1.0) {
            if (error) *error = QStringLiteral("Emotion channel outside [0,1]: ") + key;
            return false;
        }
    }
    return true;
}

bool validGazePayload(const QJsonObject& payload, QString* error) {
    if (!payload.contains(QStringLiteral("gaze"))) return true;
    const auto value = payload.value(QStringLiteral("gaze"));
    if (!value.isObject()) {
        if (error) *error = QStringLiteral("avatar.state gaze must be an object");
        return false;
    }

    const auto gaze = value.toObject();
    struct FieldLimit { const char* name; double low; double high; };
    static const FieldLimit fields[] = {
        {"left_yaw_deg", -25.0, 25.0},
        {"left_pitch_deg", -15.0, 15.0},
        {"right_yaw_deg", -25.0, 25.0},
        {"right_pitch_deg", -15.0, 15.0},
        {"blink_left", 0.0, 1.0},
        {"blink_right", 0.0, 1.0}
    };
    for (const auto& field : fields) {
        const auto key = QString::fromLatin1(field.name);
        const auto component = gaze.value(key);
        if (!component.isDouble()) {
            if (error) *error = QStringLiteral("Gaze field must be numeric: ") + key;
            return false;
        }
        const double number = component.toDouble();
        if (!std::isfinite(number) || number < field.low || number > field.high) {
            if (error) *error = QStringLiteral("Gaze field outside supported range: ") + key;
            return false;
        }
    }

    if (gaze.contains(QStringLiteral("ambient_luminance"))) {
        const auto luminance = gaze.value(QStringLiteral("ambient_luminance"));
        if (!luminance.isDouble() || !std::isfinite(luminance.toDouble()) ||
            luminance.toDouble() < 0.0 || luminance.toDouble() > 1.0) {
            if (error) *error = QStringLiteral("Gaze ambient_luminance must be numeric in [0,1]");
            return false;
        }
    }
    return true;
}

bool validMhrExpressionPayload(const QJsonObject& payload, QString* error) {
    const auto value = payload.value(QStringLiteral("coefficients"));
    if (!value.isArray()) {
        if (error) *error = QStringLiteral("avatar.mhr.expression requires a coefficients array");
        return false;
    }
    const auto coefficients = value.toArray();
    if (coefficients.size() != 72) {
        if (error) *error = QStringLiteral("avatar.mhr.expression requires exactly 72 coefficients");
        return false;
    }
    for (qsizetype index = 0; index < coefficients.size(); ++index) {
        const auto coefficient = coefficients.at(index);
        if (!coefficient.isDouble()) {
            if (error) *error = QStringLiteral("MHR coefficient must be numeric at index ") + QString::number(index);
            return false;
        }
        const double number = coefficient.toDouble();
        if (!std::isfinite(number) || number < 0.0 || number > 1.0) {
            if (error) *error = QStringLiteral("MHR coefficient outside [0,1] at index ") + QString::number(index);
            return false;
        }
    }
    return true;
}

bool validVisemePayload(const QJsonObject& payload, QString* error) {
    const auto turnId = payload.value(QStringLiteral("turn_id"));
    const auto eventsValue = payload.value(QStringLiteral("events"));
    if (!turnId.isString() || turnId.toString().isEmpty() ||
        turnId.toString().size() > 128 || !eventsValue.isArray()) {
        if (error) *error = QStringLiteral("speech.visemes requires a valid turn_id and events array");
        return false;
    }
    const auto events = eventsValue.toArray();
    if (events.isEmpty() || events.size() > 64) {
        if (error) *error = QStringLiteral("speech.visemes event count must be between 1 and 64");
        return false;
    }
    const bool hasBatchIndex = payload.contains(QStringLiteral("batch_index"));
    const bool hasBatchCount = payload.contains(QStringLiteral("batch_count"));
    if (hasBatchIndex != hasBatchCount) {
        if (error) *error = QStringLiteral("speech.visemes batch_index and batch_count must be supplied together");
        return false;
    }
    if (hasBatchIndex) {
        const auto indexValue = payload.value(QStringLiteral("batch_index"));
        const auto countValue = payload.value(QStringLiteral("batch_count"));
        if (!indexValue.isDouble() || !countValue.isDouble()) {
            if (error) *error = QStringLiteral("speech.visemes batch metadata must be numeric");
            return false;
        }
        const double index = indexValue.toDouble();
        const double count = countValue.toDouble();
        if (!std::isfinite(index) || !std::isfinite(count) ||
            std::floor(index) != index || std::floor(count) != count ||
            count < 1.0 || count > 8.0 || index < 0.0 || index >= count) {
            if (error) *error = QStringLiteral("speech.visemes batch metadata is outside supported bounds");
            return false;
        }
    }
    static const QStringList allowed = {
        QStringLiteral("sil"), QStringLiteral("PP"), QStringLiteral("FF"),
        QStringLiteral("TH"), QStringLiteral("DD"), QStringLiteral("kk"),
        QStringLiteral("CH"), QStringLiteral("SS"), QStringLiteral("nn"),
        QStringLiteral("RR"), QStringLiteral("aa"), QStringLiteral("E"),
        QStringLiteral("ih"), QStringLiteral("oh"), QStringLiteral("ou"),
        QStringLiteral("RU_DENTAL"), QStringLiteral("RU_PALATAL"),
        QStringLiteral("RU_SIBILANT"), QStringLiteral("RU_POSTALVEOLAR"),
        QStringLiteral("RU_VELAR"), QStringLiteral("RU_TRILL"),
        QStringLiteral("RU_LATERAL")
    };
    double previousEventEndMs = -1.0;
    for (const auto& value : events) {
        if (!value.isObject()) {
            if (error) *error = QStringLiteral("Each viseme event must be an object");
            return false;
        }
        const auto event = value.toObject();
        const auto offset = event.value(QStringLiteral("offset_ms"));
        const auto duration = event.value(QStringLiteral("duration_ms"));
        const auto viseme = event.value(QStringLiteral("viseme"));
        const auto weight = event.value(QStringLiteral("weight"));
        if (!offset.isDouble() || !duration.isDouble() || !viseme.isString() || !weight.isDouble()) {
            if (error) *error = QStringLiteral("Viseme event has missing or invalid fields");
            return false;
        }
        const double o = offset.toDouble(), d = duration.toDouble(), w = weight.toDouble();
        if (!std::isfinite(o) || o < 0.0 || o > 30000.0 ||
            !std::isfinite(d) || d < 1.0 || d > 2000.0 ||
            !std::isfinite(w) || w < 0.0 || w > 1.0 ||
            !allowed.contains(viseme.toString())) {
            if (error) *error = QStringLiteral("Viseme event values are outside the supported range");
            return false;
        }
        if (o < previousEventEndMs) {
            if (error) *error = QStringLiteral("Viseme events must be ordered and non-overlapping");
            return false;
        }
        previousEventEndMs = o + d;
    }
    return true;
}

bool validSpeechAudioPayload(const QJsonObject& payload, QString* error) {
    const auto turnId = payload.value(QStringLiteral("turn_id"));
    const auto encoding = payload.value(QStringLiteral("encoding"));
    const auto rate = payload.value(QStringLiteral("sample_rate"));
    const auto channels = payload.value(QStringLiteral("channels"));
    const auto index = payload.value(QStringLiteral("chunk_index"));
    const auto count = payload.value(QStringLiteral("chunk_count"));
    const auto byteCount = payload.value(QStringLiteral("byte_count"));
    const auto data = payload.value(QStringLiteral("data"));
    if (!turnId.isString() || turnId.toString().isEmpty() || turnId.toString().size() > 128 ||
        encoding.toString() != QStringLiteral("pcm_s16le") ||
        !rate.isDouble() || !std::isfinite(rate.toDouble()) || rate.toDouble() != 16000.0 ||
        !channels.isDouble() || !std::isfinite(channels.toDouble()) || channels.toDouble() != 1.0 ||
        !index.isDouble() || !count.isDouble() || !byteCount.isDouble() || !data.isString() ||
        !std::isfinite(index.toDouble()) || !std::isfinite(count.toDouble()) ||
        !std::isfinite(byteCount.toDouble()) ||
        std::floor(index.toDouble()) != index.toDouble() ||
        std::floor(count.toDouble()) != count.toDouble() ||
        std::floor(byteCount.toDouble()) != byteCount.toDouble()) {
        if (error) *error = QStringLiteral("Invalid speech.audio metadata");
        return false;
    }
    const int chunkIndex = index.toInt(-1);
    const int chunkCount = count.toInt(0);
    const int bytes = byteCount.toInt(-1);
    const QByteArray encoded = data.toString().toLatin1();
    const QByteArray decoded = QByteArray::fromBase64(encoded);
    if (chunkCount < 1 || chunkCount > 128 || chunkIndex < 0 || chunkIndex >= chunkCount ||
        bytes < 2 || bytes > 12 * 1024 || (bytes % 2) != 0 ||
        decoded.size() != bytes || decoded.toBase64() != encoded) {
        if (error) *error = QStringLiteral("speech.audio chunk bounds or Base64 payload are invalid");
        return false;
    }
    return true;
}

bool validAvatarQualityPayload(const QJsonObject& payload, QString* error) {
    const auto version = payload.value(QStringLiteral("policy_version"));
    const auto tier = payload.value(QStringLiteral("tier"));
    const auto screen = payload.value(QStringLiteral("screen_percentage"));
    const auto texture = payload.value(QStringLiteral("texture_pool_mb"));
    const auto shadows = payload.value(QStringLiteral("shadow_quality"));
    const auto effects = payload.value(QStringLiteral("effects_quality"));
    const auto animation = payload.value(QStringLiteral("animation_update_hz"));
    const auto hair = payload.value(QStringLiteral("hair_quality"));
    const auto postProcessing = payload.value(QStringLiteral("enable_post_processing"));
    const auto threeDimensional = payload.value(QStringLiteral("enable_three_dimensional_avatar"));
    const auto applyChanges = payload.value(QStringLiteral("apply_changes"));
    const auto safetyLimited = payload.value(QStringLiteral("safety_limited"));

    const auto isIntegerInRange = [](const QJsonValue& value, double minimum, double maximum) {
        if (!value.isDouble()) return false;
        const double number = value.toDouble();
        return std::isfinite(number) && std::floor(number) == number &&
               number >= minimum && number <= maximum;
    };

    if (!isIntegerInRange(version, 1.0, 1.0) ||
        !tier.isString() ||
        (tier.toString() != QStringLiteral("Minimal") &&
         tier.toString() != QStringLiteral("Balanced") &&
         tier.toString() != QStringLiteral("High")) ||
        !isIntegerInRange(screen, 50.0, 100.0) ||
        !isIntegerInRange(texture, 128.0, 8192.0) ||
        !isIntegerInRange(shadows, 0.0, 3.0) ||
        !isIntegerInRange(effects, 0.0, 3.0) ||
        !isIntegerInRange(animation, 5.0, 120.0) ||
        !hair.isString() ||
        (hair.toString() != QStringLiteral("cards") &&
         hair.toString() != QStringLiteral("strands")) ||
        !postProcessing.isBool() || !threeDimensional.isBool() ||
        !applyChanges.isBool() || !safetyLimited.isBool()) {
        if (error) *error = QStringLiteral("Invalid avatar quality recommendation payload");
        return false;
    }
    return true;
}

bool validate(const Message& message, QString* error) {
    if (message.protocol != kProtocolVersion) {
        if (error) *error = QStringLiteral("Unsupported companion protocol version");
        return false;
    }
    if (!isKnownType(message.type)) {
        if (error) *error = QStringLiteral("Unknown companion event type");
        return false;
    }
    if (message.session_id.isEmpty() || message.session_id.size() > 128) {
        if (error) *error = QStringLiteral("Invalid companion session id");
        return false;
    }
    if (message.sequence == 0 || message.sequence > 9007199254740991ULL) {
        if (error) *error = QStringLiteral("Sequence must be greater than zero");
        return false;
    }
    if (message.type == QStringLiteral("avatar.mhr.expression") &&
        !validMhrExpressionPayload(message.payload, error)) return false;
    if (message.type == QStringLiteral("avatar.mhr.expression.cleared") &&
        !message.payload.isEmpty()) {
        if (error) *error = QStringLiteral("avatar.mhr.expression.cleared payload must be empty");
        return false;
    }
    if (message.type == QStringLiteral("speech.visemes") &&
        !validVisemePayload(message.payload, error)) return false;
    if (message.type == QStringLiteral("speech.audio") &&
        !validSpeechAudioPayload(message.payload, error)) return false;
    if (message.type == QStringLiteral("avatar.quality.recommendation") &&
        !validAvatarQualityPayload(message.payload, error)) return false;
    if (message.type == QStringLiteral("avatar.state")) {
        if (!message.payload.contains(QStringLiteral("emotion")) ||
            !validEmotionPayload(message.payload, error)) {
            if (error && error->isEmpty()) *error = QStringLiteral("avatar.state requires all eight emotion channels");
            return false;
        }
        if (!validGazePayload(message.payload, error)) return false;
    }
    return true;
}

} // namespace

QByteArray encode(const Message& message, QString* error) {
    QString validationError;
    if (!validate(message, &validationError)) {
        if (error) *error = validationError;
        return {};
    }

    QJsonObject root;
    root.insert(QStringLiteral("protocol"), message.protocol);
    root.insert(QStringLiteral("type"), message.type);
    root.insert(QStringLiteral("session_id"), message.session_id);
    root.insert(QStringLiteral("sequence"), static_cast<qint64>(message.sequence));
    root.insert(QStringLiteral("payload"), message.payload);
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (bytes.size() > kMaxMessageBytes) {
        if (error) *error = QStringLiteral("Companion message exceeds size limit");
        return {};
    }
    if (error) error->clear();
    return bytes;
}

ValidationResult decode(const QByteArray& bytes) {
    ValidationResult result;
    if (bytes.isEmpty() || bytes.size() > kMaxMessageBytes) {
        result.error = QStringLiteral("Companion message is empty or exceeds size limit");
        return result;
    }

    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        result.error = QStringLiteral("Companion message is not a valid JSON object");
        return result;
    }

    const auto root = document.object();
    const auto protocol = root.value(QStringLiteral("protocol"));
    const auto sequence = root.value(QStringLiteral("sequence"));
    const auto type = root.value(QStringLiteral("type"));
    const auto session = root.value(QStringLiteral("session_id"));
    const auto payload = root.value(QStringLiteral("payload"));
    if (!protocol.isDouble() || !sequence.isDouble() || !type.isString() ||
        !session.isString() || !payload.isObject()) {
        result.error = QStringLiteral("Companion message is missing required fields or has invalid types");
        return result;
    }

    const double protocolNumber = protocol.toDouble();
    const double sequenceNumber = sequence.toDouble();
    if (!std::isfinite(protocolNumber) || protocolNumber < 0 ||
        std::floor(protocolNumber) != protocolNumber ||
        protocolNumber > static_cast<double>(std::numeric_limits<int>::max()) ||
        !std::isfinite(sequenceNumber) || sequenceNumber < 1 ||
        std::floor(sequenceNumber) != sequenceNumber ||
        sequenceNumber > 9007199254740991.0 ||
        sequenceNumber > static_cast<double>(std::numeric_limits<qint64>::max())) {
        result.error = QStringLiteral("Companion protocol or sequence number is invalid");
        return result;
    }

    result.message.protocol = static_cast<int>(protocolNumber);
    result.message.type = type.toString();
    result.message.session_id = session.toString();
    result.message.sequence = static_cast<quint64>(sequenceNumber);
    result.message.payload = payload.toObject();
    if (!validate(result.message, &result.error)) return result;

    result.success = true;
    return result;
}

} // namespace automind::companion

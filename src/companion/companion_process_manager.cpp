#include "companion_process_manager.hpp"

#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QJsonDocument>
#include <QUuid>

namespace automind::companion {

CompanionProcessManager::CompanionProcessManager(QObject* parent)
    : QObject(parent) {
    startupTimer_.setSingleShot(true);
    authenticationTimer_.setSingleShot(true);
    connect(&startupTimer_, &QTimer::timeout, this, [this] {
        failAndStop(QStringLiteral("Companion process startup timed out"));
    });
    connect(&authenticationTimer_, &QTimer::timeout, this, [this] {
        failAndStop(QStringLiteral("Companion authentication timed out"));
    });
    connect(&process_, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        failAndStop(process_.errorString());
    });
    connect(&process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus status) {
        startupTimer_.stop();
        authenticationTimer_.stop();
        server_.stop();
        token_.clear();
        if (status == QProcess::CrashExit || code != 0)
            emit failed(QStringLiteral("Companion exited unexpectedly (code %1)").arg(code));
        emit stopped();
    });
    connect(&server_, &CompanionServer::authenticated, this, [this] {
        authenticationTimer_.stop();
        startupTimer_.stop();
        emit ready();
    });
    connect(&server_, &CompanionServer::messageReceived, this,
            [this](const Message& message) {
        if (message.type == QStringLiteral("companion.health"))
            emit healthMessage(message.payload);
        if (message.type == QStringLiteral("companion.error"))
            emit failed(message.payload.value(QStringLiteral("message")).toString(
                QStringLiteral("Companion reported an unspecified error")));
        if (message.type == QStringLiteral("companion.closed"))
            stop();
    });
    connect(&server_, &CompanionServer::connectionClosed, this, [this] {
        // Keep the listener and the same ephemeral session alive briefly so a
        // transient UE5/network restart can reconnect without restarting Qt.
        if (process_.state() != QProcess::NotRunning) {
            // Allow the Unreal client's bounded reconnect backoff (up to 30 s)
            // plus its 8 s authentication handshake window.
            authenticationTimer_.start(40000);
        }
    });
    connect(&server_, &CompanionServer::protocolError, this,
            [this](const QString& reason) { emit failed(reason); });
}

bool CompanionProcessManager::start(const QString& executable,
                                    const QStringList& arguments,
                                    QString* error) {
    if (process_.state() != QProcess::NotRunning) {
        if (error) *error = QStringLiteral("Companion is already running");
        return false;
    }
    if (executable.trimmed().isEmpty()) {
        if (error) *error = QStringLiteral("Companion executable path is empty");
        return false;
    }

    outboundSequence_ = 0;
    sessionId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    token_ = QUuid::createUuid().toString(QUuid::WithoutBraces) +
             QUuid::createUuid().toString(QUuid::WithoutBraces);
    QString serverError;
    if (!server_.start(sessionId_, token_, &serverError)) {
        if (error) *error = serverError;
        token_.clear();
        return false;
    }

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // The Unreal companion needs only its one-time session token; never inherit the host cloud API key.
    environment.remove(QStringLiteral("AUTOMINDAI_API_KEY"));
    environment.insert(QStringLiteral("AUTOMINDAI_COMPANION_HOST"),
                       QStringLiteral("127.0.0.1"));
    environment.insert(QStringLiteral("AUTOMINDAI_COMPANION_PORT"),
                       QString::number(server_.port()));
    environment.insert(QStringLiteral("AUTOMINDAI_COMPANION_SESSION"), sessionId_);
    // Ephemeral per-launch credential; never log it or persist it.
    environment.insert(QStringLiteral("AUTOMINDAI_COMPANION_TOKEN"), token_);
    process_.setProcessEnvironment(environment);
    process_.setProgram(executable);
    process_.setArguments(arguments);
    process_.start();
    // Allow the companion's complete bounded retry schedule plus its
    // authentication handshake before declaring initial startup failed.
    startupTimer_.start(45000);
    authenticationTimer_.start(40000);
    if (error) error->clear();
    return true;
}

void CompanionProcessManager::stop() {
    startupTimer_.stop();
    authenticationTimer_.stop();
    server_.stop();
    token_.clear();
    if (process_.state() == QProcess::NotRunning) {
        emit stopped();
        return;
    }
    process_.terminate();
    if (!process_.waitForFinished(2000)) {
        process_.kill();
        process_.waitForFinished(1000);
    }
}

bool CompanionProcessManager::isRunning() const {
    return process_.state() != QProcess::NotRunning;
}
bool CompanionProcessManager::isConnected() const {
    return server_.isAuthenticated();
}

bool CompanionProcessManager::sendAvatarState(const QJsonObject& payload, QString* error) {
    if (!server_.isAuthenticated()) {
        if (error) *error = QStringLiteral("Unreal companion is not connected");
        return false;
    }
    Message message;
    message.type = QStringLiteral("avatar.state");
    message.session_id = sessionId_;
    message.sequence = ++outboundSequence_;
    message.payload = payload;
    if (!server_.send(message, error)) {
        --outboundSequence_;
        return false;
    }
    return true;
}

bool CompanionProcessManager::sendSpeechStarted(const QString& turnId, qint64 playbackStartUnixMs,
                                                 QString* error) {
    if (playbackStartUnixMs <= 0) {
        if (error) *error = QStringLiteral("Invalid scheduled speech playback timestamp");
        return false;
    }
    return sendSpeechMessage(QStringLiteral("speech.started"), turnId, nullptr, 0, 1,
                             playbackStartUnixMs, error);
}

bool CompanionProcessManager::sendSpeechVisemes(const QString& turnId,
                                                const QJsonArray& events,
                                                quint32 batchIndex,
                                                quint32 batchCount,
                                                QString* error) {
    if (events.isEmpty() || events.size() > 64 || batchCount == 0 ||
        batchCount > 8 || batchIndex >= batchCount) {
        if (error) *error = QStringLiteral("Invalid speech viseme batch bounds");
        return false;
    }
    return sendSpeechMessage(QStringLiteral("speech.visemes"), turnId, &events,
                             batchIndex, batchCount, 0, error);
}

bool CompanionProcessManager::sendSpeechAudio(const QString& turnId, const QByteArray& pcmS16le,
                                                quint32 sampleRate, QString* error) {
    constexpr qsizetype kChunkBytes = 12 * 1024;
    constexpr qsizetype kMaxChunks = 128;
    constexpr qsizetype kMaxAudioBytes = 1024 * 1024;
    if (!server_.isAuthenticated()) {
        if (error) *error = QStringLiteral("Unreal companion is not connected");
        return false;
    }
    if (turnId.isEmpty() || turnId.size() > 128 || sampleRate != 16000 ||
        pcmS16le.isEmpty() || (pcmS16le.size() % 2) != 0 ||
        pcmS16le.size() > kMaxAudioBytes) {
        if (error) *error = QStringLiteral("Invalid PCM audio turn, format or size");
        return false;
    }
    const qsizetype chunkCount = (pcmS16le.size() + kChunkBytes - 1) / kChunkBytes;
    if (chunkCount < 1 || chunkCount > kMaxChunks) {
        if (error) *error = QStringLiteral("PCM audio chunk count exceeds limit");
        return false;
    }
    for (qsizetype index = 0; index < chunkCount; ++index) {
        const QByteArray chunk = pcmS16le.mid(index * kChunkBytes, kChunkBytes);
        Message message;
        message.type = QStringLiteral("speech.audio");
        message.session_id = sessionId_;
        message.sequence = ++outboundSequence_;
        message.payload.insert(QStringLiteral("turn_id"), turnId);
        message.payload.insert(QStringLiteral("encoding"), QStringLiteral("pcm_s16le"));
        message.payload.insert(QStringLiteral("sample_rate"), static_cast<int>(sampleRate));
        message.payload.insert(QStringLiteral("channels"), 1);
        message.payload.insert(QStringLiteral("chunk_index"), static_cast<int>(index));
        message.payload.insert(QStringLiteral("chunk_count"), static_cast<int>(chunkCount));
        message.payload.insert(QStringLiteral("byte_count"), chunk.size());
        message.payload.insert(QStringLiteral("data"), QString::fromLatin1(chunk.toBase64()));
        if (!server_.send(message, error)) {
            --outboundSequence_;
            return false;
        }
    }
    if (error) error->clear();
    return true;
}

bool CompanionProcessManager::sendSpeechEnded(const QString& turnId, QString* error) {
    return sendSpeechMessage(QStringLiteral("speech.ended"), turnId, nullptr, 0, 1, 0, error);
}

bool CompanionProcessManager::sendAvatarQualityRecommendation(
    const automind::runtime::AvatarQualitySettings& settings, QString* error) {
    if (!server_.isAuthenticated()) {
        if (error) *error = QStringLiteral("Unreal companion is not connected");
        return false;
    }

    QString tier;
    switch (settings.tier) {
    case automind::runtime::PerformanceTier::Minimal:
        tier = QStringLiteral("Minimal");
        break;
    case automind::runtime::PerformanceTier::Balanced:
        tier = QStringLiteral("Balanced");
        break;
    case automind::runtime::PerformanceTier::High:
        tier = QStringLiteral("High");
        break;
    }

    Message message;
    message.type = QStringLiteral("avatar.quality.recommendation");
    message.session_id = sessionId_;
    message.sequence = ++outboundSequence_;
    message.payload.insert(QStringLiteral("policy_version"), 1);
    message.payload.insert(QStringLiteral("tier"), tier);
    message.payload.insert(QStringLiteral("screen_percentage"), settings.screen_percentage);
    message.payload.insert(QStringLiteral("texture_pool_mb"), static_cast<int>(settings.texture_pool_mb));
    message.payload.insert(QStringLiteral("shadow_quality"), settings.shadow_quality);
    message.payload.insert(QStringLiteral("effects_quality"), settings.effects_quality);
    message.payload.insert(QStringLiteral("animation_update_hz"), settings.animation_update_hz);
    message.payload.insert(QStringLiteral("hair_quality"),
        settings.hair_quality == automind::runtime::AvatarHairQuality::Strands
            ? QStringLiteral("strands") : QStringLiteral("cards"));
    message.payload.insert(QStringLiteral("enable_post_processing"), settings.enable_post_processing);
    message.payload.insert(QStringLiteral("enable_three_dimensional_avatar"),
                           settings.enable_three_dimensional_avatar);
    message.payload.insert(QStringLiteral("apply_changes"), settings.apply_changes);
    message.payload.insert(QStringLiteral("safety_limited"), settings.safety_limited);

    if (!server_.send(message, error)) {
        --outboundSequence_;
        return false;
    }
    return true;
}

bool CompanionProcessManager::sendSpeechMessage(const QString& type, const QString& turnId,
                                                const QJsonArray* events, quint32 batchIndex, quint32 batchCount,
                                                qint64 playbackStartUnixMs, QString* error) {
    if (!server_.isAuthenticated()) {
        if (error) *error = QStringLiteral("Unreal companion is not connected");
        return false;
    }
    if (turnId.isEmpty() || turnId.size() > 128) {
        if (error) *error = QStringLiteral("Invalid speech turn id");
        return false;
    }
    Message message;
    message.type = type;
    message.session_id = sessionId_;
    message.sequence = ++outboundSequence_;
    message.payload.insert(QStringLiteral("turn_id"), turnId);
    if (type == QStringLiteral("speech.started"))
        message.payload.insert(QStringLiteral("playback_start_unix_ms"), playbackStartUnixMs);
    if (events) {
        message.payload.insert(QStringLiteral("events"), *events);
        message.payload.insert(QStringLiteral("batch_index"), static_cast<int>(batchIndex));
        message.payload.insert(QStringLiteral("batch_count"), static_cast<int>(batchCount));
    }
    if (!server_.send(message, error)) {
        --outboundSequence_;
        return false;
    }
    return true;
}

void CompanionProcessManager::failAndStop(const QString& reason) {
    emit failed(reason);
    stop();
}

} // namespace automind::companion

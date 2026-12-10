#pragma once

#include "companion_server.hpp"
#include "runtime/avatar_quality_policy.hpp"

#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QJsonArray>
#include <QJsonObject>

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
    [[nodiscard]] bool sendAvatarState(const QJsonObject& payload, QString* error = nullptr);
    [[nodiscard]] bool sendSpeechStarted(const QString& turnId, qint64 playbackStartUnixMs,
                                         QString* error = nullptr);
    [[nodiscard]] bool sendSpeechVisemes(const QString& turnId, const QJsonArray& events,
                                          quint32 batchIndex, quint32 batchCount,
                                          QString* error = nullptr);
    [[nodiscard]] bool sendSpeechAudio(const QString& turnId, const QByteArray& pcmS16le,
                                       quint32 sampleRate, QString* error = nullptr);
    [[nodiscard]] bool sendSpeechEnded(const QString& turnId, QString* error = nullptr);
    [[nodiscard]] bool sendAvatarQualityRecommendation(
        const automind::runtime::AvatarQualitySettings& settings, QString* error = nullptr);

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
    quint64 outboundSequence_{0};
    [[nodiscard]] bool sendSpeechMessage(const QString& type, const QString& turnId,
                                         const QJsonArray* events, quint32 batchIndex, quint32 batchCount,
                                         qint64 playbackStartUnixMs, QString* error);
};

} // namespace automind::companion

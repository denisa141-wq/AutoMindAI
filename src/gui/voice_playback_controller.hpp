#pragma once

#include <QAudioFormat>
#include <QBuffer>
#include <QObject>
#include <QString>
#include <QPointer>
#include <QVector>
#include <QTimer>

#include <cstdint>
#include <memory>
#include <vector>

#include "voice/canora_voice_engine.hpp"
#include "voice/piper_voice_engine.hpp"
#include "voice/qwen3_tts_voice_engine.hpp"

class QAudioSink;
class QThread;
class AvatarPresentationBridge;
class ProfileController;
namespace automind::companion { class CompanionProcessManager; }

class VoicePlaybackController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY enabledChanged)
    Q_PROPERTY(bool outputEnabled READ outputEnabled WRITE setOutputEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool speaking READ speaking NOTIFY speakingChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(float speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(QString engine READ engine WRITE setEngine NOTIFY engineChanged)

public:
    explicit VoicePlaybackController(QString configPath,
                                     ProfileController* profile,
                                     AvatarPresentationBridge* avatar,
                                     automind::companion::CompanionProcessManager* companion = nullptr,
                                     QObject* parent = nullptr);
    ~VoicePlaybackController() override;

    [[nodiscard]] bool enabled() const noexcept;
    [[nodiscard]] bool outputEnabled() const noexcept;
    void setOutputEnabled(bool enabled);
    [[nodiscard]] bool speaking() const noexcept;
    [[nodiscard]] QString status() const;
    [[nodiscard]] float speed() const noexcept;
    [[nodiscard]] QString engine() const;

    Q_INVOKABLE void setSpeed(float speed);
    Q_INVOKABLE void setEngine(const QString& engineId);
    Q_INVOKABLE bool setEnabled(bool enabled);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void testVoice();

public slots:
    void speak(const QString& text);

signals:
    void enabledChanged();
    void speakingChanged();
    void statusChanged();
    void speedChanged();
    void engineChanged();

private:
    void setStatus(QString status);
    void setSpeaking(bool speaking);
    void startPlayback(const automind::voice::AudioBuffer& audio, const QString& text,
                        const std::vector<automind::voice::PhonemeTiming>& phonemeTimings);
    void updateLipSync();

    std::shared_ptr<automind::voice::CanoraVoiceEngine> engine_;
    std::shared_ptr<automind::voice::Qwen3TtsVoiceEngine> qwen3Engine_;
    std::shared_ptr<automind::voice::PiperVoiceEngine> piperEngine_;
    std::shared_ptr<automind::voice::PiperVoiceEngine> piperMaleEngine_;
    std::shared_ptr<automind::voice::VoiceManager> voiceManager_;
    QString preferredEngineId_{QStringLiteral("canora")};
    QString configPath_;
    QString voiceSettingsPath_;
    automind::voice::VoiceStyle voiceStyle_{automind::voice::VoiceStyle::Calm};
    QPointer<AvatarPresentationBridge> avatar_;
    QPointer<ProfileController> profile_;
    automind::companion::CompanionProcessManager* companion_{nullptr};
    QString activeTurnId_;
    QThread* synthesisThread_{nullptr};
    std::uint64_t synthesisGeneration_{0};
    QAudioSink* audioSink_{nullptr};
    QTimer* lipSyncTimer_{nullptr};
    QBuffer playbackBuffer_;
    std::vector<float> playbackEnvelope_;
    std::uint32_t playbackSampleRate_{0};
    bool enabled_{false};
    float speed_{1.0F};
    bool speaking_{false};
    QString status_;
};

#include "voice_playback_controller.hpp"

#include "avatar_presentation_bridge.hpp"
#include "profile_controller.hpp"
#include "voice/viseme_timeline.hpp"
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
#include "companion/companion_process_manager.hpp"
#endif

#include <QAudioDevice>
#include <QDebug>
#include <QAudioSink>
#include <QDateTime>
#include <QJsonDocument>
#include <QMediaDevices>
#include <QDir>
#include <QFileInfo>
#include <QMetaObject>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace {

QString resolveFromApplicationRoot(const QString& value, const QString& root) {
    if (value.isEmpty()) return {};
    const QFileInfo info(value);
    return info.isAbsolute() ? info.absoluteFilePath() : QDir(root).absoluteFilePath(value);
}

template <typename T>
void appendNative(QByteArray& target, T value) {
    target.append(reinterpret_cast<const char*>(&value), static_cast<qsizetype>(sizeof(T)));
}

} // namespace

VoicePlaybackController::VoicePlaybackController(QString configPath,
                                                 ProfileController* profile,
                                                 AvatarPresentationBridge* avatar,
                                                 automind::companion::CompanionProcessManager* companion,
                                                 QObject* parent)
    : QObject(parent), configPath_(configPath), avatar_(avatar), profile_(profile), companion_(companion), playbackBuffer_(this) {
    const QFileInfo configInfo(configPath);
    const QString applicationRoot = QDir(configInfo.absolutePath()).absoluteFilePath(QStringLiteral(".."));
    const QString userConfigDirectory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!userConfigDirectory.isEmpty() && QDir().mkpath(userConfigDirectory))
        voiceSettingsPath_ = QDir(userConfigDirectory).filePath(QStringLiteral("voice.ini"));
    QSettings settings(configPath, QSettings::IniFormat);
    enabled_ = settings.value(QStringLiteral("voice.enabled"), false).toBool();
    speed_ = settings.value(QStringLiteral("voice.speed"), 1.0).toFloat();
    if (!std::isfinite(speed_) || speed_ < 0.5F || speed_ > 2.0F) speed_ = 1.0F;
    if (!voiceSettingsPath_.isEmpty()) {
        QSettings userVoiceSettings(voiceSettingsPath_, QSettings::IniFormat);
        enabled_ = userVoiceSettings.value(QStringLiteral("voice.enabled"), enabled_).toBool();
        const float savedSpeed = userVoiceSettings.value(QStringLiteral("voice.speed"), speed_).toFloat();
        if (std::isfinite(savedSpeed) && savedSpeed >= 0.5F && savedSpeed <= 2.0F)
            speed_ = savedSpeed;
    }
    const QString configuredVoiceStyle = settings.value(
        QStringLiteral("assistant.voice_style"), QStringLiteral("calm")).toString().trimmed().toLower();
    if (configuredVoiceStyle == QStringLiteral("technical"))
        voiceStyle_ = automind::voice::VoiceStyle::Technical;
    else if (configuredVoiceStyle == QStringLiteral("friendly"))
        voiceStyle_ = automind::voice::VoiceStyle::Friendly;
    else if (configuredVoiceStyle == QStringLiteral("neutral"))
        voiceStyle_ = automind::voice::VoiceStyle::Neutral;
    else
        voiceStyle_ = automind::voice::VoiceStyle::Calm;
    lipSyncTimer_ = new QTimer(this);
    lipSyncTimer_->setInterval(30);
    connect(lipSyncTimer_, &QTimer::timeout, this, &VoicePlaybackController::updateLipSync);

    preferredEngineId_ = settings.value(QStringLiteral("voice.engine"),
        QStringLiteral("canora")).toString().trimmed().toLower();
    if (!voiceSettingsPath_.isEmpty()) {
        QSettings userVoiceSettings(voiceSettingsPath_, QSettings::IniFormat);
        const QString savedEngine = userVoiceSettings.value(
            QStringLiteral("voice.engine"), preferredEngineId_).toString().trimmed().toLower();
        if (savedEngine == QStringLiteral("canora") || savedEngine == QStringLiteral("piper") ||
            savedEngine == QStringLiteral("qwen3"))
            preferredEngineId_ = savedEngine;
    }
    const QString python = settings.value(QStringLiteral("voice.python"),
        QStringLiteral("python")).toString();
    const QString worker = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.worker"), QStringLiteral("tools/canora_worker.py")).toString(),
        applicationRoot);
    const QString modelDirectory = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.model_dir"), QStringLiteral("models/canora-russian")).toString(),
        applicationRoot);
    const QString onnxModel = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.onnx_model"),
        QStringLiteral("models/canora-russian/onnx/model_quantized.onnx")).toString(),
        applicationRoot);
    const QString piperExecutable = settings.value(
        QStringLiteral("voice.piper_executable"), QStringLiteral("piper")).toString();
    const QString piperModel = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.piper_model"), QStringLiteral("models/piper/ru_RU-irina-medium.onnx")).toString(),
        applicationRoot);
    const QString piperMaleModel = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.piper_male_model"), QString{}).toString(),
        applicationRoot);
    const bool qwen3Enabled = settings.value(QStringLiteral("voice.qwen3.enabled"), false).toBool();
    const QString qwen3Python = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.qwen3.python"), QStringLiteral(".venv-qwen3/Scripts/python.exe")).toString(),
        applicationRoot);
    const QString qwen3Worker = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.qwen3.worker"), QStringLiteral("tools/qwen3_tts_worker.py")).toString(),
        applicationRoot);
    const QString qwen3ModelDirectory = resolveFromApplicationRoot(settings.value(
        QStringLiteral("voice.qwen3.model_dir"), QStringLiteral("models/qwen3-tts-1.7b-voicedesign")).toString(),
        applicationRoot);
    const QString qwen3Device = settings.value(
        QStringLiteral("voice.qwen3.device"), QStringLiteral("auto")).toString();
    if (qwen3Enabled) {
        qwen3Engine_ = std::make_shared<automind::voice::Qwen3TtsVoiceEngine>(
            qwen3Python, qwen3Worker, qwen3ModelDirectory, qwen3Device);
    }

    engine_ = std::make_shared<automind::voice::CanoraVoiceEngine>(
        python, worker, modelDirectory, onnxModel);
    piperEngine_ = std::make_shared<automind::voice::PiperVoiceEngine>(
        piperExecutable, piperModel);
    if (!piperMaleModel.isEmpty()) {
        piperMaleEngine_ = std::make_shared<automind::voice::PiperVoiceEngine>(
            piperExecutable, piperMaleModel);
    }
    voiceManager_ = std::make_shared<automind::voice::VoiceManager>();
    if (qwen3Engine_) voiceManager_->add_engine(qwen3Engine_);
    voiceManager_->add_engine(engine_);
    voiceManager_->add_engine(piperEngine_);
    voiceManager_->set_preferred_engine(preferredEngineId_.toStdString());
    const auto updateProfileVoiceStatus = [this]() {
        if (!profile_) return;
        const QString voiceId = profile_->voiceId();
        const bool maleVoice = voiceId.contains(QStringLiteral("male"), Qt::CaseInsensitive) &&
            !voiceId.contains(QStringLiteral("female"), Qt::CaseInsensitive);
        if (maleVoice) {
            if (preferredEngineId_ == QStringLiteral("qwen3") && qwen3Engine_ && qwen3Engine_->is_available())
                setStatus(QStringLiteral("Мужской голос Qwen3-TTS настроен; модель загрузится при первом синтезе."));
            else
                setStatus(piperMaleEngine_ && piperMaleEngine_->is_available()
                    ? QStringLiteral("Мужская модель Piper готова.")
                    : QStringLiteral("Мужской голос не настроен: установите Qwen3-TTS или укажите модель Piper."));
        } else if (voiceManager_ && !voiceManager_->active_engine_id().empty()) {
            setStatus(QStringLiteral("Голосовой движок настроен: ") +
                QString::fromStdString(voiceManager_->active_engine_id()));
        } else {
            setStatus(QStringLiteral("Женский голос недоступен: установите Canora или Piper."));
        }
    };
    if (!enabled_) {
        setStatus(QStringLiteral("Голосовой вывод отключён в системных настройках."));
    } else if (profile_ && !profile_->speechEnabled()) {
        setStatus(QStringLiteral("Голосовые ответы отключены в профиле ассистента."));
    } else {
        updateProfileVoiceStatus();
    }
    if (profile_) {
        connect(profile_, &ProfileController::profileChanged, this, [this, updateProfileVoiceStatus]() {
            emit enabledChanged();
            // Disabling profile speech must stop an already running playback,
            // not merely prevent the next call to speak().
            if (!enabled_ || (profile_ && !profile_->speechEnabled())) {
                stop();
                setStatus(!enabled_
                    ? QStringLiteral("Голосовой вывод отключён в системных настройках.")
                    : QStringLiteral("Голосовые ответы отключены в профиле ассистента."));
                return;
            }
            updateProfileVoiceStatus();
        });
    }
}

VoicePlaybackController::~VoicePlaybackController() {
    stop();
    if (synthesisThread_) {
        synthesisThread_->wait();
        delete synthesisThread_;
        synthesisThread_ = nullptr;
    }
}

bool VoicePlaybackController::enabled() const noexcept {
    return enabled_ && (!profile_ || profile_->speechEnabled());
}
bool VoicePlaybackController::outputEnabled() const noexcept { return enabled_; }
void VoicePlaybackController::setOutputEnabled(bool enabled) {
    // Q_PROPERTY setters must return void. Notify even on persistence failure so
    // QML re-reads the unchanged value and restores the switch state.
    if (!setEnabled(enabled)) emit enabledChanged();
}
bool VoicePlaybackController::speaking() const noexcept { return speaking_; }
QString VoicePlaybackController::status() const { return status_; }
float VoicePlaybackController::speed() const noexcept { return speed_; }
QString VoicePlaybackController::engine() const { return preferredEngineId_; }

void VoicePlaybackController::setSpeed(float speed) {
    if (!std::isfinite(speed) || speed < 0.5F || speed > 2.0F) return;
    if (std::abs(speed_ - speed) < 0.001F) return;
    speed_ = speed;
    QSettings settings(voiceSettingsPath_.isEmpty() ? configPath_ : voiceSettingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("voice.speed"), speed_);
    settings.sync();
    setStatus(settings.status() == QSettings::NoError
        ? QStringLiteral("Скорость речи сохранена.")
        : QStringLiteral("Не удалось сохранить скорость речи."));
    emit speedChanged();
}

void VoicePlaybackController::setEngine(const QString& engineId) {
    const QString normalized = engineId.trimmed().toLower();
    if (normalized != QStringLiteral("canora") && normalized != QStringLiteral("piper") &&
        normalized != QStringLiteral("qwen3")) return;
    if (normalized == preferredEngineId_) return;
    preferredEngineId_ = normalized;
    QSettings settings(voiceSettingsPath_.isEmpty() ? configPath_ : voiceSettingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("voice.engine"), preferredEngineId_);
    settings.sync();
    if (normalized == QStringLiteral("qwen3") && !qwen3Engine_)
        setStatus(QStringLiteral("Qwen3-TTS выключен в конфигурации. Установите модель и включите voice.qwen3.enabled."));
    else
        setStatus(QStringLiteral("Предпочтительный голосовой движок: ") + preferredEngineId_);
    emit engineChanged();
}

void VoicePlaybackController::setStatus(QString status) {
    if (status_ == status) return;
    status_ = std::move(status);
    emit statusChanged();
}

void VoicePlaybackController::setSpeaking(bool speaking) {
    if (speaking_ == speaking) return;
    speaking_ = speaking;
    emit speakingChanged();
    if (avatar_) {
        if (speaking_) avatar_->setSpeaking(true);
        else {
            avatar_->setSpeechLevel(0.0F);
            avatar_->setSpeaking(false);
        }
    }
}

bool VoicePlaybackController::setEnabled(bool enabled) {
    if (enabled_ == enabled) return true;

    // Persist the system-level switch separately from the assistant profile's
    // speech permission. Keep the old runtime value if the settings write fails.
    QSettings settings(voiceSettingsPath_.isEmpty() ? configPath_ : voiceSettingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("voice.enabled"), enabled);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        setStatus(QStringLiteral("Не удалось сохранить системную настройку голосового вывода."));
        return false;
    }

    enabled_ = enabled;
    emit enabledChanged();
    if (!enabled_) {
        stop();
        setStatus(QStringLiteral("Голосовой вывод отключён в системных настройках."));
        return true;
    }
    if (profile_ && !profile_->speechEnabled()) {
        stop();
        setStatus(QStringLiteral("Голосовые ответы отключены в профиле ассистента."));
        return true;
    }

    const QString voiceId = profile_ ? profile_->voiceId() : QStringLiteral("vera");
    const bool maleVoice = voiceId.contains(QStringLiteral("male"), Qt::CaseInsensitive) &&
        !voiceId.contains(QStringLiteral("female"), Qt::CaseInsensitive);
    if (maleVoice) {
        if (preferredEngineId_ == QStringLiteral("qwen3") && qwen3Engine_ && qwen3Engine_->is_available())
            setStatus(QStringLiteral("Мужской голос Qwen3-TTS настроен; модель загрузится при первом синтезе."));
        else
            setStatus(piperMaleEngine_ && piperMaleEngine_->is_available()
                ? QStringLiteral("Мужская модель Piper готова.")
                : QStringLiteral("Мужской голос не настроен: установите Qwen3-TTS или укажите модель Piper."));
    } else if (!voiceManager_ || voiceManager_->active_engine_id().empty()) {
        setStatus(QStringLiteral("Голос включён, но Canora и Piper не настроены."));
    } else {
        setStatus(QStringLiteral("Голосовой движок готов: ") +
            QString::fromStdString(voiceManager_->active_engine_id()));
    }
    return true;
}

void VoicePlaybackController::stop() {
    // Invalidate any synthesis result that has not reached the audio device yet.
    ++synthesisGeneration_;
    if (lipSyncTimer_) lipSyncTimer_->stop();
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
    if (!activeTurnId_.isEmpty() && companion_) {
        QString ignored;
        (void)companion_->sendSpeechEnded(activeTurnId_, &ignored);
    }
#endif
    activeTurnId_.clear();
    if (audioSink_) audioSink_->stop();
    if (playbackBuffer_.isOpen()) playbackBuffer_.close();
    playbackEnvelope_.clear();
    playbackSampleRate_ = 0;
    if (avatar_) avatar_->setSynthesizing(false);
    setSpeaking(false);
    if (audioSink_) {
        audioSink_->deleteLater();
        audioSink_ = nullptr;
    }
}

void VoicePlaybackController::testVoice() {
    speak(QStringLiteral("Проверка голосового движка AutoMindAI. Система готова к работе."));
}

void VoicePlaybackController::speak(const QString& text) {
    if (!enabled() || text.trimmed().isEmpty()) return;
    if (synthesisThread_) {
        setStatus(QStringLiteral("Предыдущий фрагмент речи ещё синтезируется."));
        return;
    }

    const QString profileVoiceId = profile_ ? profile_->voiceId() : QStringLiteral("vera");
    const bool maleVoice = profileVoiceId.contains(QStringLiteral("male"), Qt::CaseInsensitive) &&
        !profileVoiceId.contains(QStringLiteral("female"), Qt::CaseInsensitive);
    const bool qwen3Available = preferredEngineId_ == QStringLiteral("qwen3") &&
        qwen3Engine_ && qwen3Engine_->is_available();
    if (maleVoice && !qwen3Available && (!piperMaleEngine_ || !piperMaleEngine_->is_available())) {
        setStatus(QStringLiteral("Для мужского голоса установите Qwen3-TTS или настройте voice.piper_male_model."));
        return;
    }
    if (!maleVoice && (!voiceManager_ || voiceManager_->active_engine_id().empty())) {
        setStatus(QStringLiteral("Женский голос недоступен: установите Canora или настройте Piper."));
        return;
    }
    const QString preferred = maleVoice && !qwen3Available ? QStringLiteral("piper") : preferredEngineId_;
    const auto qwen3Engine = qwen3Engine_;
    const auto canoraEngine = engine_;
    const auto piperEngine = maleVoice ? piperMaleEngine_ : piperEngine_;
    const float requestedSpeed = speed_;
    const auto requestedStyle = voiceStyle_;

    stop();
    const std::uint64_t requestedGeneration = synthesisGeneration_;
    if (avatar_) avatar_->setSynthesizing(true);
    setStatus(QStringLiteral("Синтезирую речь..."));
    const std::string utf8 = text.toUtf8().toStdString();
    synthesisThread_ = QThread::create([this, utf8, maleVoice, preferred, qwen3Available, qwen3Engine, canoraEngine, piperEngine, requestedSpeed, requestedStyle, requestedGeneration]() {
        automind::voice::VoiceManager manager;
        if (qwen3Available) manager.add_engine(qwen3Engine);
        if (maleVoice) {
            // Never silently substitute a female voice for a male profile.
            if (piperEngine) manager.add_engine(piperEngine);
        } else {
            manager.add_engine(canoraEngine);
            manager.add_engine(piperEngine);
        }
        manager.set_preferred_engine(preferred.toStdString());
        automind::voice::VoiceRequest request;
        request.text = utf8;
        // "vera" remains the Canora female fallback identifier; Qwen maps it to female voice design.
        request.voice_id = maleVoice ? std::string{"male"} : std::string{"vera"};
        request.style = requestedStyle;
        request.speed = requestedSpeed;
        auto result = manager.synthesize(request);
        QMetaObject::invokeMethod(this, [this, result = std::move(result), text = QString::fromUtf8(utf8.c_str()), requestedGeneration]() mutable {
            if (!enabled() || requestedGeneration != synthesisGeneration_) return;
            if (!result.success) {
                if (avatar_) avatar_->setSynthesizing(false);
                setStatus(QStringLiteral("Ошибка синтеза речи: ") +
                    QString::fromStdString(result.error));
                return;
            }
            startPlayback(result.audio, text, result.phoneme_timings);
        }, Qt::QueuedConnection);
    });

    QThread* startedThread = synthesisThread_;
    connect(startedThread, &QThread::finished, this, [this, startedThread]() {
        if (synthesisThread_ == startedThread) synthesisThread_ = nullptr;
        startedThread->deleteLater();
    });
    startedThread->start();
}

void VoicePlaybackController::startPlayback(
    const automind::voice::AudioBuffer& audio, const QString& text,
    const std::vector<automind::voice::PhonemeTiming>& phonemeTimings) {
    if (avatar_) avatar_->setSynthesizing(false);
    if (audio.samples.empty() || audio.sample_rate == 0 ||
        (audio.channels != 1 && audio.channels != 2) ||
        (audio.samples.size() % audio.channels) != 0) {
        setStatus(QStringLiteral("Голосовой движок вернул пустой или неподдерживаемый звук."));
        return;
    }

    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        setStatus(QStringLiteral("Не найдено устройство вывода звука."));
        return;
    }

    QAudioFormat format = device.preferredFormat();
    if (format.sampleRate() <= 0 || format.channelCount() <= 0 ||
        format.sampleFormat() == QAudioFormat::Unknown) {
        setStatus(QStringLiteral("Аудиоустройство вернуло неподдерживаемый формат."));
        return;
    }

    const std::size_t sourceFrames = audio.samples.size() / audio.channels;
    const auto targetFrames = static_cast<std::size_t>(std::ceil(
        static_cast<double>(sourceFrames) * format.sampleRate() / audio.sample_rate));
    if (targetFrames == 0 || targetFrames > 30'000'000U) {
        setStatus(QStringLiteral("Размер аудиобуфера превышает безопасный предел."));
        return;
    }

    playbackEnvelope_.resize(targetFrames);
    QByteArray pcm;
    const auto bytesPerSample = format.bytesPerFrame() / format.channelCount();
    if (bytesPerSample <= 0) {
        setStatus(QStringLiteral("Не удалось определить формат аудиосэмпла."));
        playbackEnvelope_.clear();
        return;
    }
    pcm.reserve(static_cast<qsizetype>(targetFrames) * format.channelCount() * bytesPerSample);

    for (std::size_t frame = 0; frame < targetFrames; ++frame) {
        const double sourcePosition = static_cast<double>(frame) * audio.sample_rate / format.sampleRate();
        const auto first = std::min(static_cast<std::size_t>(sourcePosition), sourceFrames - 1);
        const auto second = std::min(first + 1, sourceFrames - 1);
        const float fraction = static_cast<float>(sourcePosition - first);
        const auto sourceSample = [&](std::size_t index, int channel) {
            if (audio.channels == 1) return audio.samples[index];
            if (format.channelCount() == 1) {
                return (audio.samples[index * 2] + audio.samples[index * 2 + 1]) * 0.5F;
            }
            return audio.samples[index * 2 + std::min(channel, 1)];
        };
        const float monoFirst = audio.channels == 1
            ? audio.samples[first]
            : (audio.samples[first * 2] + audio.samples[first * 2 + 1]) * 0.5F;
        const float monoSecond = audio.channels == 1
            ? audio.samples[second]
            : (audio.samples[second * 2] + audio.samples[second * 2 + 1]) * 0.5F;
        const float mono = monoFirst + (monoSecond - monoFirst) * fraction;
        playbackEnvelope_[frame] = mono;

        for (int channel = 0; channel < format.channelCount(); ++channel) {
            const float left = sourceSample(first, channel);
            const float right = sourceSample(second, channel);
            const float sample = std::clamp(left + (right - left) * fraction, -1.0F, 1.0F);
            switch (format.sampleFormat()) {
            case QAudioFormat::UInt8: {
                const auto value = static_cast<quint8>(std::lround((sample + 1.0F) * 127.5F));
                appendNative(pcm, value);
                break;
            }
            case QAudioFormat::Int16: {
                const auto value = static_cast<qint16>(std::lround(sample * 32767.0F));
                appendNative(pcm, value);
                break;
            }
            case QAudioFormat::Int32: {
                const auto value = static_cast<qint32>(std::llround(
                    static_cast<double>(sample) * 2147483647.0));
                appendNative(pcm, value);
                break;
            }
            case QAudioFormat::Float:
                appendNative(pcm, sample);
                break;
            default:
                setStatus(QStringLiteral("Аудиоформат не поддерживается."));
                playbackEnvelope_.clear();
                return;
            }
        }
    }

    playbackSampleRate_ = static_cast<std::uint32_t>(format.sampleRate());
    playbackBuffer_.setData(pcm);
    if (!playbackBuffer_.open(QIODevice::ReadOnly)) {
        setStatus(QStringLiteral("Не удалось открыть буфер воспроизведения."));
        playbackEnvelope_.clear();
        return;
    }

    audioSink_ = new QAudioSink(device, format, this);
    connect(audioSink_, &QAudioSink::stateChanged, this, [this](QAudio::State state) {
        if (state == QAudio::IdleState) {
            stop();
            setStatus(QStringLiteral("Воспроизведение завершено."));
        } else if (state == QAudio::StoppedState && audioSink_ &&
                   audioSink_->error() != QAudio::NoError) {
            const auto error = audioSink_->error();
            stop();
            setStatus(QStringLiteral("Ошибка аудиовывода: ") + QString::number(static_cast<int>(error)));
        }
    });

    setSpeaking(true);
    bool bScheduleSynchronizedStart = false;
    qint64 playbackStartUnixMs = 0;
#ifdef AUTOMINDAI_HAS_COMPANION_WEBSOCKETS
    if (companion_ && companion_->isConnected()) {
            const std::uint64_t durationMs = static_cast<std::uint64_t>(
                (targetFrames * 1000ULL + static_cast<std::uint64_t>(format.sampleRate()) / 2U) /
                static_cast<std::uint64_t>(format.sampleRate()));
            if (durationMs > 0 && durationMs <= 30000) {
                activeTurnId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
                QString transportError;
                constexpr qint64 kSpeechPreRollMs = 150;
                playbackStartUnixMs = QDateTime::currentMSecsSinceEpoch() + kSpeechPreRollMs;
                if (companion_->sendSpeechStarted(activeTurnId_, playbackStartUnixMs, &transportError)) {
                    bScheduleSynchronizedStart = true;
                    const std::uint64_t sourceDurationMs =
                        (static_cast<std::uint64_t>(sourceFrames) * 1000ULL +
                         audio.sample_rate / 2U) / audio.sample_rate;
                    std::string alignmentRejection;
                    auto timeline = automind::voice::build_viseme_timeline(
                        phonemeTimings,
                        static_cast<std::uint32_t>(std::min<std::uint64_t>(sourceDurationMs, 30000ULL)),
                        static_cast<std::uint32_t>(durationMs), 512, &alignmentRejection);
                    QString timelineSource = QStringLiteral("MFA");
                    if (timeline.empty()) {
                        // Preserve the explicit approximate fallback, but never hide why
                        // the aligned path was rejected.
                        timelineSource = QStringLiteral("text-fallback");
                        if (alignmentRejection.empty())
                            alignmentRejection = phonemeTimings.empty()
                                ? "MFA alignment unavailable or returned no phone intervals"
                                : "MFA timeline was rejected without a detailed reason";
                        timeline = automind::voice::build_viseme_timeline(
                            text.toUtf8().toStdString(), static_cast<std::uint32_t>(durationMs));
                    }
                    qInfo().noquote()
                        << "[VoiceViseme] source=" << timelineSource
                        << " events=" << static_cast<qulonglong>(timeline.size())
                        << " reason=" << QString::fromStdString(alignmentRejection);

                    // Send a bounded 16 kHz mono PCM copy to Unreal for audio-reactive
                    // avatar processing. Qt remains the only audio output device.
                    QByteArray companionPcm;
                    constexpr int kCompanionSampleRate = 16000;
                    const std::size_t companionFrames = static_cast<std::size_t>(std::llround(
                        static_cast<double>(playbackEnvelope_.size()) * kCompanionSampleRate /
                        static_cast<double>(format.sampleRate())));
                    companionPcm.reserve(static_cast<qsizetype>(companionFrames * 2U));
                    for (std::size_t frame = 0; frame < companionFrames; ++frame) {
                        const double position = static_cast<double>(frame) * format.sampleRate() /
                            kCompanionSampleRate;
                        const auto first = std::min(static_cast<std::size_t>(position),
                                                    playbackEnvelope_.size() - 1U);
                        const auto second = std::min(first + 1U, playbackEnvelope_.size() - 1U);
                        const float fraction = static_cast<float>(position - first);
                        const float sample = std::clamp(
                            playbackEnvelope_[first] +
                            (playbackEnvelope_[second] - playbackEnvelope_[first]) * fraction,
                            -1.0F, 1.0F);
                        const auto value = static_cast<qint16>(std::lround(sample * 32767.0F));
                        companionPcm.append(static_cast<char>(value & 0xff));
                        companionPcm.append(static_cast<char>((static_cast<quint16>(value) >> 8) & 0xff));
                    }
                    if (!companion_->sendSpeechAudio(activeTurnId_, companionPcm,
                                                     kCompanionSampleRate, &transportError)) {
                        qWarning().noquote() << "[VoiceAudio] companion PCM delivery failed:" << transportError;
                        (void)companion_->sendSpeechEnded(activeTurnId_);
                        activeTurnId_.clear();
                        bScheduleSynchronizedStart = false;
                    }

                    QJsonArray events;
                    for (const auto& event : timeline) {
                        events.append(QJsonObject{
                            {QStringLiteral("offset_ms"), static_cast<int>(event.offset_ms)},
                            {QStringLiteral("duration_ms"), static_cast<int>(event.duration_ms)},
                            {QStringLiteral("viseme"), QString::fromStdString(event.viseme)},
                            {QStringLiteral("weight"), event.weight}
                        });
                    }
                    constexpr int kMaxEventsPerBatch = 64;
                    const qsizetype batchCount = (events.size() + kMaxEventsPerBatch - 1) /
                        kMaxEventsPerBatch;
                    bool batchesSent = true;
                    for (qsizetype batchIndex = 0; batchIndex < batchCount; ++batchIndex) {
                        QJsonArray batch;
                        const qsizetype first = batchIndex * kMaxEventsPerBatch;
                        const qsizetype last = std::min<qsizetype>(
                            first + kMaxEventsPerBatch, events.size());
                        for (qsizetype index = first; index < last; ++index)
                            batch.append(events.at(index));
                        if (!companion_->sendSpeechVisemes(
                                activeTurnId_, batch, static_cast<quint32>(batchIndex),
                                static_cast<quint32>(batchCount), &transportError)) {
                            batchesSent = false;
                            qWarning().noquote()
                                << "[VoiceViseme] batch delivery failed:"
                                << batchIndex << "/" << batchCount << transportError;
                            break;
                        }
                    }
                    if (!batchesSent) {
                        (void)companion_->sendSpeechEnded(activeTurnId_);
                        activeTurnId_.clear();
                        bScheduleSynchronizedStart = false;
                    }
                } else {
                    activeTurnId_.clear();
                }
            }
    }
#endif

    const QPointer<QAudioSink> pendingSink = audioSink_;
    const QString scheduledTurnId = bScheduleSynchronizedStart ? activeTurnId_ : QString();
    const qint64 delayMs = bScheduleSynchronizedStart
        ? std::max<qint64>(0, playbackStartUnixMs - QDateTime::currentMSecsSinceEpoch())
        : 0;
    QTimer::singleShot(static_cast<int>(std::min<qint64>(delayMs, 1000)), this,
        [this, pendingSink, scheduledTurnId]() {
            if (!pendingSink || audioSink_ != pendingSink ||
                (!scheduledTurnId.isEmpty() && activeTurnId_ != scheduledTurnId)) return;
            pendingSink->start(&playbackBuffer_);
            if (pendingSink->error() != QAudio::NoError) {
                const auto error = pendingSink->error();
                stop();
                setStatus(QStringLiteral("Не удалось запустить аудиовывод: ") +
                    QString::number(static_cast<int>(error)));
                return;
            }
            if (lipSyncTimer_) lipSyncTimer_->start();
            setStatus(QStringLiteral("Воспроизведение речи AutoMindAI."));
        });
}

void VoicePlaybackController::updateLipSync() {
    if (!audioSink_ || playbackEnvelope_.empty() || playbackSampleRate_ == 0) return;
    const auto currentFrame = static_cast<std::size_t>(
        audioSink_->processedUSecs() * static_cast<qint64>(playbackSampleRate_) / 1'000'000);
    const std::size_t window = std::max<std::size_t>(1, playbackSampleRate_ * 30U / 1000U);
    const std::size_t begin = std::min(currentFrame, playbackEnvelope_.size());
    const std::size_t end = std::min(begin + window, playbackEnvelope_.size());
    if (end <= begin) return;

    double sum = 0.0;
    for (std::size_t i = begin; i < end; ++i) {
        const double sample = playbackEnvelope_[i];
        sum += sample * sample;
    }
    const float rms = static_cast<float>(std::sqrt(sum / static_cast<double>(end - begin)));
    if (avatar_) avatar_->setSpeechLevel(std::clamp(rms * 5.0F, 0.0F, 1.0F));
}

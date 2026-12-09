#pragma once

#include "voice/voice_engine.hpp"

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QThread>

class QObject;
class QProcess;

namespace automind::voice {

// Optional local Qwen3-TTS VoiceDesign adapter with one resident Python worker.
// Model files are never downloaded by this class.
class Qwen3TtsVoiceEngine final : public IVoiceEngine {
public:
    Qwen3TtsVoiceEngine(QString python_executable, QString worker_script,
                        QString model_directory, QString device = QStringLiteral("auto"));
    ~Qwen3TtsVoiceEngine() override;

    Qwen3TtsVoiceEngine(const Qwen3TtsVoiceEngine&) = delete;
    Qwen3TtsVoiceEngine& operator=(const Qwen3TtsVoiceEngine&) = delete;

    [[nodiscard]] std::string engine_id() const override;
    [[nodiscard]] bool is_available() const noexcept override;
    [[nodiscard]] SynthesisResult synthesize(const VoiceRequest& request) override;

private:
    QString python_executable_;
    QString worker_script_;
    QString model_directory_;
    QString device_;
    QThread worker_thread_;
    QThread* owner_thread_{nullptr};
    QObject* worker_context_{nullptr};
    QProcess* process_{nullptr};
    QByteArray stdout_buffer_;
    QMutex request_mutex_;
};

} // namespace automind::voice

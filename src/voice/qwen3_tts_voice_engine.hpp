#pragma once

#include "voice/voice_engine.hpp"

#include <QString>

namespace automind::voice {

// Optional local Qwen3-TTS VoiceDesign adapter. Model files are never downloaded by this class.
class Qwen3TtsVoiceEngine final : public IVoiceEngine {
public:
    Qwen3TtsVoiceEngine(QString python_executable, QString worker_script,
                        QString model_directory, QString device = QStringLiteral("auto"));

    [[nodiscard]] std::string engine_id() const override;
    [[nodiscard]] bool is_available() const noexcept override;
    [[nodiscard]] SynthesisResult synthesize(const VoiceRequest& request) override;

private:
    QString python_executable_;
    QString worker_script_;
    QString model_directory_;
    QString device_;
};

} // namespace automind::voice

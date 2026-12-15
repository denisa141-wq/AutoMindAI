#pragma once

#include "voice/voice_engine.hpp"
#include <QString>

namespace automind::voice {

// Local Piper CLI adapter. Executable, model and model metadata must already exist.
class PiperVoiceEngine final : public IVoiceEngine {
public:
    PiperVoiceEngine(QString executable, QString model_path);

    [[nodiscard]] std::string engine_id() const override;
    [[nodiscard]] bool is_available() const noexcept override;
    [[nodiscard]] SynthesisResult synthesize(const VoiceRequest& request) override;

private:
    QString executable_;
    QString model_path_;
};

} // namespace automind::voice

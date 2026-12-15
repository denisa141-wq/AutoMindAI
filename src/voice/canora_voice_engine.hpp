#pragma once

#include "voice/voice_engine.hpp"
#include <QString>

namespace automind::voice {

// Runs the Canora ONNX/G2P worker as an isolated Python process.
// Call synthesize() from a worker thread; it waits for the bounded process timeout.
class CanoraVoiceEngine final : public IVoiceEngine {
public:
    CanoraVoiceEngine(QString python_executable, QString worker_script,
                      QString model_directory, QString onnx_model_path);

    [[nodiscard]] std::string engine_id() const override;
    [[nodiscard]] bool is_available() const noexcept override;
    [[nodiscard]] SynthesisResult synthesize(const VoiceRequest& request) override;

private:
    QString python_executable_;
    QString worker_script_;
    QString model_directory_;
    QString onnx_model_path_;
};

} // namespace automind::voice

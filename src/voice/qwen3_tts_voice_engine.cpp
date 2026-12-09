#include "voice/qwen3_tts_voice_engine.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace automind::voice {
namespace {

std::uint16_t read_u16(const QByteArray& data, qsizetype offset) {
    const auto a = static_cast<std::uint8_t>(data.at(offset));
    const auto b = static_cast<std::uint8_t>(data.at(offset + 1));
    return static_cast<std::uint16_t>(a | (static_cast<std::uint16_t>(b) << 8U));
}

std::uint32_t read_u32(const QByteArray& data, qsizetype offset) {
    const auto a = static_cast<std::uint8_t>(data.at(offset));
    const auto b = static_cast<std::uint8_t>(data.at(offset + 1));
    const auto c = static_cast<std::uint8_t>(data.at(offset + 2));
    const auto d = static_cast<std::uint8_t>(data.at(offset + 3));
    return static_cast<std::uint32_t>(a) | (static_cast<std::uint32_t>(b) << 8U) |
        (static_cast<std::uint32_t>(c) << 16U) | (static_cast<std::uint32_t>(d) << 24U);
}

SynthesisResult read_pcm16_wav(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {false, {}, "Qwen3-TTS worker did not create an audio file."};
    const QByteArray data = file.readAll();
    if (data.size() < 44 || data.left(4) != "RIFF" || data.mid(8, 4) != "WAVE") {
        return {false, {}, "Qwen3-TTS worker returned an invalid WAV file."};
    }

    std::uint16_t format = 0, channels = 0, bits = 0;
    std::uint32_t sampleRate = 0, pcmBytes = 0;
    qsizetype pcmOffset = -1;
    qsizetype offset = 12;
    while (offset + 8 <= data.size()) {
        const auto chunkSize = read_u32(data, offset + 4);
        const qsizetype payload = offset + 8;
        if (chunkSize > static_cast<std::uint32_t>(data.size()) ||
            payload + static_cast<qsizetype>(chunkSize) > data.size()) break;
        if (data.mid(offset, 4) == "fmt " && chunkSize >= 16) {
            format = read_u16(data, payload);
            channels = read_u16(data, payload + 2);
            sampleRate = read_u32(data, payload + 4);
            bits = read_u16(data, payload + 14);
        } else if (data.mid(offset, 4) == "data") {
            pcmOffset = payload;
            pcmBytes = chunkSize;
        }
        offset = payload + static_cast<qsizetype>(chunkSize) + (chunkSize & 1U);
    }
    if (format != 1 || bits != 16 || channels != 1 || sampleRate < 8'000 ||
        sampleRate > 192'000 || pcmOffset < 0 || pcmBytes == 0 || (pcmBytes % 2U) != 0 ||
        pcmBytes > sampleRate * 120U * 2U) {
        return {false, {}, "Qwen3-TTS WAV must be mono PCM16, 8–192 kHz and no longer than 120 seconds."};
    }

    AudioBuffer audio;
    audio.sample_rate = sampleRate;
    audio.channels = 1;
    audio.samples.reserve(pcmBytes / 2U);
    for (std::uint32_t i = 0; i < pcmBytes / 2U; ++i) {
        const auto raw = read_u16(data, pcmOffset + static_cast<qsizetype>(i * 2U));
        audio.samples.push_back(std::clamp(
            static_cast<float>(static_cast<std::int16_t>(raw)) / 32768.0F, -1.0F, 1.0F));
    }
    return {true, std::move(audio), {}};
}

QString style_instruction(const VoiceRequest& request) {
    const bool male = request.voice_id == "male";
    const QString voice = male
        ? QStringLiteral("Мужской голос среднего регистра, естественный и разборчивый.")
        : QStringLiteral("Женский голос среднего регистра, естественный и разборчивый.");
    QString style;
    switch (request.style) {
    case VoiceStyle::Calm:
        style = QStringLiteral("Говори спокойно, мягко, с ровным темпом и без резких интонаций.");
        break;
    case VoiceStyle::Technical:
        style = QStringLiteral("Говори как опытный технический специалист: чётко, уверенно, нейтрально, выделяй важные термины.");
        break;
    case VoiceStyle::Friendly:
        style = QStringLiteral("Говори доброжелательно и естественно, с умеренно тёплой интонацией.");
        break;
    case VoiceStyle::Neutral:
    default:
        style = QStringLiteral("Говори естественно и нейтрально, без театральной выразительности.");
        break;
    }
    QString pace;
    if (request.speed < 0.9F)
        pace = QStringLiteral("Темп речи немного медленнее обычного.");
    else if (request.speed > 1.1F)
        pace = QStringLiteral("Темп речи немного быстрее обычного, сохраняя чёткость.");
    return voice + QLatin1Char(' ') + style + QLatin1Char(' ') + pace;
}

} // namespace

Qwen3TtsVoiceEngine::Qwen3TtsVoiceEngine(QString pythonExecutable, QString workerScript,
                                         QString modelDirectory, QString device)
    : python_executable_(std::move(pythonExecutable)),
      worker_script_(std::move(workerScript)),
      model_directory_(std::move(modelDirectory)),
      device_(std::move(device)) {}

std::string Qwen3TtsVoiceEngine::engine_id() const { return "qwen3"; }

bool Qwen3TtsVoiceEngine::is_available() const noexcept {
    const QFileInfo python(python_executable_);
    const bool pythonAvailable = python.isFile() ||
        !QStandardPaths::findExecutable(python_executable_).isEmpty();
    const QFileInfo worker(worker_script_);
    const QFileInfo config(model_directory_ + QStringLiteral("/config.json"));
    const QFileInfo tokenizer(model_directory_ + QStringLiteral("/speech_tokenizer"));
    return pythonAvailable && worker.exists() && worker.isFile() &&
        config.exists() && config.isFile() && tokenizer.exists() && tokenizer.isDir();
}

SynthesisResult Qwen3TtsVoiceEngine::synthesize(const VoiceRequest& request) {
    if (!is_available()) {
        return {false, {}, "Qwen3-TTS is not configured. Install the isolated runtime and local model first."};
    }
    if (request.text.empty() || request.text.size() > 16'384 ||
        !std::isfinite(request.speed) || request.speed < 0.5F || request.speed > 2.0F) {
        return {false, {}, "Invalid Qwen3-TTS request."};
    }
    if (request.voice_id != "male" && request.voice_id != "female") {
        return {false, {}, "Qwen3-TTS voice_id must be male or female."};
    }

    QTemporaryFile output;
    output.setAutoRemove(true);
    if (!output.open()) return {false, {}, "Could not create a temporary Qwen3-TTS WAV file."};
    const QString outputPath = output.fileName();
    output.close();

    QJsonObject payload;
    payload.insert(QStringLiteral("text"), QString::fromUtf8(
        request.text.data(), static_cast<qsizetype>(request.text.size())));
    payload.insert(QStringLiteral("language"), QStringLiteral("Russian"));
    payload.insert(QStringLiteral("instruction"), style_instruction(request));
    payload.insert(QStringLiteral("output"), outputPath);

    QProcess process;
    process.setProgram(python_executable_);
    process.setArguments({worker_script_, QStringLiteral("--model-dir"), model_directory_,
                          QStringLiteral("--device"), device_});
    process.setProcessChannelMode(QProcess::SeparateChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("HF_HUB_OFFLINE"), QStringLiteral("1"));
    environment.insert(QStringLiteral("TRANSFORMERS_OFFLINE"), QStringLiteral("1"));
    process.setProcessEnvironment(environment);
    process.start();
    if (!process.waitForStarted(15'000)) {
        return {false, {}, "Could not start Qwen3-TTS Python runtime: " +
            process.errorString().toStdString()};
    }
    const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact) + '\n';
    if (process.write(json) != json.size()) {
        process.kill();
        process.waitForFinished(5'000);
        return {false, {}, "Could not send the Qwen3-TTS request."};
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(600'000)) {
        process.kill();
        process.waitForFinished(5'000);
        return {false, {}, "Qwen3-TTS exceeded the 600-second synthesis timeout."};
    }
    const QByteArray response = process.readAllStandardOutput();
    const QByteArray diagnostics = process.readAllStandardError();
    const auto document = QJsonDocument::fromJson(response);
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 ||
        !document.isObject() || !document.object().value(QStringLiteral("ok")).toBool()) {
        const QString detail = document.object().value(QStringLiteral("error")).toString();
        const QByteArray message = !detail.isEmpty() ? detail.toUtf8() :
            (diagnostics.isEmpty() ? response : diagnostics);
        return {false, {}, "Qwen3-TTS worker failed: " + message.left(1024).toStdString()};
    }
    return read_pcm16_wav(outputPath);
}

} // namespace automind::voice

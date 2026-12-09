#include "voice/canora_voice_engine.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryFile>
#include <QStandardPaths>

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
    return static_cast<std::uint32_t>(a) |
        (static_cast<std::uint32_t>(b) << 8U) |
        (static_cast<std::uint32_t>(c) << 16U) |
        (static_cast<std::uint32_t>(d) << 24U);
}

std::vector<PhonemeTiming> parse_phoneme_timings(const QByteArray& response) {
    const auto document = QJsonDocument::fromJson(response);
    if (!document.isObject()) return {};
    const auto values = document.object().value(QStringLiteral("phoneme_timings")).toArray();
    if (values.isEmpty() || values.size() > 512) return {};

    std::vector<PhonemeTiming> timings;
    timings.reserve(static_cast<std::size_t>(values.size()));
    for (const auto& value : values) {
        if (!value.isObject()) return {};
        const auto object = value.toObject();
        const auto phoneme = object.value(QStringLiteral("phoneme"));
        const auto offset = object.value(QStringLiteral("offset_ms"));
        const auto duration = object.value(QStringLiteral("duration_ms"));
        if (!phoneme.isString() || !offset.isDouble() || !duration.isDouble()) return {};
        const double offsetValue = offset.toDouble(-1.0);
        const double durationValue = duration.toDouble(-1.0);
        if (offsetValue < 0.0 || durationValue <= 0.0 ||
            offsetValue > 30000.0 || durationValue > 2000.0) return {};
        timings.push_back({
            phoneme.toString().toUtf8().toStdString(),
            static_cast<std::uint32_t>(offsetValue),
            static_cast<std::uint32_t>(durationValue),
            1.0F
        });
    }
    return timings;
}

SynthesisResult read_pcm16_wav(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {false, {}, "Canora worker did not create an audio file."};
    const QByteArray data = file.readAll();
    if (data.size() < 44 || data.left(4) != "RIFF" || data.mid(8, 4) != "WAVE") {
        return {false, {}, "Canora worker returned an invalid WAV file."};
    }

    std::uint16_t format = 0;
    std::uint16_t channels = 0;
    std::uint16_t bits = 0;
    std::uint32_t sampleRate = 0;
    qsizetype pcmOffset = -1;
    std::uint32_t pcmBytes = 0;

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

    if (format != 1 || bits != 16 || (channels != 1 && channels != 2) ||
        sampleRate < 8'000 || sampleRate > 192'000 ||
        pcmOffset < 0 || pcmBytes == 0 || (pcmBytes % (channels * 2U)) != 0) {
        return {false, {}, "Canora WAV must contain mono/stereo PCM16 audio at a supported sample rate."};
    }

    AudioBuffer audio;
    audio.sample_rate = sampleRate;
    audio.channels = static_cast<std::uint8_t>(channels);
    const auto sampleCount = pcmBytes / 2U;
    audio.samples.reserve(sampleCount);
    for (std::uint32_t i = 0; i < sampleCount; ++i) {
        const auto raw = read_u16(data, pcmOffset + static_cast<qsizetype>(i * 2U));
        const auto signedValue = static_cast<std::int16_t>(raw);
        audio.samples.push_back(std::clamp(static_cast<float>(signedValue) / 32768.0F, -1.0F, 1.0F));
    }
    return {true, std::move(audio), {}};
}

} // namespace

CanoraVoiceEngine::CanoraVoiceEngine(QString pythonExecutable, QString workerScript,
                                     QString modelDirectory, QString onnxModelPath)
    : python_executable_(std::move(pythonExecutable)),
      worker_script_(std::move(workerScript)),
      model_directory_(std::move(modelDirectory)),
      onnx_model_path_(std::move(onnxModelPath)) {}

std::string CanoraVoiceEngine::engine_id() const { return "canora"; }

bool CanoraVoiceEngine::is_available() const noexcept {
    const QFileInfo python(python_executable_);
    const bool pythonAvailable = python.isFile() ||
        !QStandardPaths::findExecutable(python_executable_).isEmpty();
    const QFileInfo worker(worker_script_);
    const QFileInfo model(onnx_model_path_);
    const QFileInfo config(model_directory_ + QStringLiteral("/config.json"));
    const QFileInfo g2p(model_directory_ + QStringLiteral("/g2p_ru.py"));
    const QFileInfo voice(model_directory_ + QStringLiteral("/voices/vera.bin"));
    return pythonAvailable && worker.exists() && worker.isFile() &&
        model.exists() && model.isFile() && config.exists() && g2p.exists() &&
        voice.exists() && voice.isFile();
}

SynthesisResult CanoraVoiceEngine::synthesize(const VoiceRequest& request) {
    if (!is_available()) {
        return {false, {}, "Canora is not configured. Check Python, worker, ONNX model, config, G2P and vera.bin paths."};
    }
    if (request.text.empty() || request.text.size() > 16'384 ||
        !std::isfinite(request.speed) || request.speed < 0.5F || request.speed > 2.0F) {
        return {false, {}, "Invalid Canora request: text must contain 1..16384 bytes and speed must be between 0.5 and 2.0."};
    }
    if (!request.voice_id.empty() && request.voice_id != "vera") {
        return {false, {}, "Canora Russian currently provides only the vera voice."};
    }

    QTemporaryFile output;
    output.setAutoRemove(true);
    if (!output.open()) return {false, {}, "Could not create a temporary WAV file for Canora."};
    const QString outputPath = output.fileName();
    output.close();

    QProcess process;
    process.setProgram(python_executable_);
    process.setArguments({
        worker_script_,
        QStringLiteral("--model-dir"), model_directory_,
        QStringLiteral("--onnx-model"), onnx_model_path_,
        QStringLiteral("--output"), outputPath
    });
    process.setProcessChannelMode(QProcess::SeparateChannels);
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("HF_HUB_OFFLINE"), QStringLiteral("1"));
    process.setProcessEnvironment(environment);
    process.start();
    if (!process.waitForStarted(10'000)) {
        return {false, {}, "Could not start the configured Python interpreter: " +
            process.errorString().toStdString()};
    }

    QJsonObject payload;
    payload.insert(QStringLiteral("text"), QString::fromUtf8(request.text.data(),
        static_cast<qsizetype>(request.text.size())));
    payload.insert(QStringLiteral("speed"), request.speed);
    const QByteArray requestJson = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    if (process.write(requestJson) != requestJson.size()) {
        process.kill();
        process.waitForFinished(5'000);
        return {false, {}, "Could not send the complete request to the Canora worker."};
    }
    process.closeWriteChannel();

    if (!process.waitForFinished(240'000)) {
        process.kill();
        process.waitForFinished(5'000);
        return {false, {}, "Canora synthesis and optional phoneme alignment timed out after 240 seconds."};
    }
    const QByteArray diagnostics = process.readAllStandardError();
    const QByteArray response = process.readAllStandardOutput();
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QByteArray detail = diagnostics.isEmpty() ? response : diagnostics;
        return {false, {}, "Canora worker failed: " + detail.left(1024).toStdString()};
    }
    auto result = read_pcm16_wav(outputPath);
    if (result.success) result.phoneme_timings = parse_phoneme_timings(response);
    return result;
}

} // namespace automind::voice

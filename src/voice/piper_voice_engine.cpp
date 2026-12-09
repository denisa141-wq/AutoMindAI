#include "voice/piper_voice_engine.hpp"

#include <QFile>
#include <QFileInfo>
#include <QProcess>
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
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(data.at(offset + static_cast<qsizetype>(i)))) << (i * 8U);
    return value;
}

SynthesisResult read_wav(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {false, {}, "Piper did not create an audio file."};
    const QByteArray data = file.readAll();
    if (data.size() < 44 || data.left(4) != "RIFF" || data.mid(8, 4) != "WAVE")
        return {false, {}, "Piper returned an invalid WAV file."};

    std::uint16_t format = 0, channels = 0, bits = 0;
    std::uint32_t rate = 0, dataBytes = 0;
    qsizetype dataOffset = -1;
    for (qsizetype offset = 12; offset + 8 <= data.size();) {
        const auto size = read_u32(data, offset + 4);
        const qsizetype payload = offset + 8;
        if (size > static_cast<std::uint32_t>(data.size()) ||
            payload + static_cast<qsizetype>(size) > data.size()) break;
        if (data.mid(offset, 4) == "fmt " && size >= 16) {
            format = read_u16(data, payload);
            channels = read_u16(data, payload + 2);
            rate = read_u32(data, payload + 4);
            bits = read_u16(data, payload + 14);
        } else if (data.mid(offset, 4) == "data") {
            dataOffset = payload;
            dataBytes = size;
        }
        offset = payload + static_cast<qsizetype>(size) + (size & 1U);
    }

    if (format != 1 || bits != 16 || (channels != 1 && channels != 2) ||
        rate < 8'000 || rate > 192'000 || dataOffset < 0 || dataBytes == 0 ||
        dataBytes % (channels * 2U) != 0)
        return {false, {}, "Piper WAV must be mono/stereo PCM16 at a supported sample rate."};

    AudioBuffer audio;
    audio.sample_rate = rate;
    audio.channels = static_cast<std::uint8_t>(channels);
    audio.samples.reserve(dataBytes / 2U);
    for (std::uint32_t i = 0; i < dataBytes / 2U; ++i) {
        const auto raw = read_u16(data, dataOffset + static_cast<qsizetype>(i * 2U));
        audio.samples.push_back(std::clamp(
            static_cast<float>(static_cast<std::int16_t>(raw)) / 32768.0F, -1.0F, 1.0F));
    }
    return {true, std::move(audio), {}};
}

} // namespace

PiperVoiceEngine::PiperVoiceEngine(QString executable, QString model_path)
    : executable_(std::move(executable)), model_path_(std::move(model_path)) {}

std::string PiperVoiceEngine::engine_id() const { return "piper"; }

bool PiperVoiceEngine::is_available() const noexcept {
    const QFileInfo executableFile(executable_);
    const bool executableAvailable = executableFile.isFile() ||
        !QStandardPaths::findExecutable(executable_).isEmpty();
    const QFileInfo model(model_path_);
    const QFileInfo metadata(model_path_ + QStringLiteral(".json"));
    return executableAvailable && model.isFile() && metadata.isFile();
}

SynthesisResult PiperVoiceEngine::synthesize(const VoiceRequest& request) {
    if (!is_available())
        return {false, {}, "Piper is unavailable. Configure voice.piper_executable and voice.piper_model with local files."};
    if (request.text.empty() || request.text.size() > 16'384 ||
        !std::isfinite(request.speed) || request.speed < 0.5F || request.speed > 2.0F)
        return {false, {}, "Invalid Piper request: text must contain 1..16384 bytes and speed must be between 0.5 and 2.0."};

    QTemporaryFile output;
    output.setAutoRemove(true);
    if (!output.open()) return {false, {}, "Could not create a temporary WAV file for Piper."};
    const QString outputPath = output.fileName();
    output.close();

    QProcess process;
    process.setProgram(executable_);
    process.setArguments({
        QStringLiteral("--model"), model_path_,
        QStringLiteral("--output_file"), outputPath,
        QStringLiteral("--length_scale"), QString::number(1.0 / request.speed, 'f', 3)
    });
    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.start();
    if (!process.waitForStarted(10'000))
        return {false, {}, "Could not start Piper: " + process.errorString().toStdString()};

    QByteArray input = QByteArray::fromStdString(request.text);
    input.append('\n');
    if (process.write(input) != input.size() || !process.waitForBytesWritten(10'000)) {
        process.kill();
        process.waitForFinished(5'000);
        return {false, {}, "Could not send text to Piper."};
    }
    process.closeWriteChannel();
    if (!process.waitForFinished(120'000)) {
        process.kill();
        process.waitForFinished(5'000);
        return {false, {}, "Piper synthesis timed out after 120 seconds."};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QByteArray error = process.readAllStandardError().left(1000);
        return {false, {}, "Piper failed: " + error.toStdString()};
    }
    return read_wav(outputPath);
}

} // namespace automind::voice

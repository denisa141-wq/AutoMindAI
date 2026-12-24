#include "voice/qwen3_tts_voice_engine.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QMutexLocker>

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


std::vector<PhonemeTiming> parse_phoneme_timings(const QJsonObject& response) {
    const auto values = response.value(QStringLiteral("phoneme_timings")).toArray();
    if (values.isEmpty() || values.size() > 512) return {};
    std::vector<PhonemeTiming> timings;
    timings.reserve(static_cast<std::size_t>(values.size()));
    std::uint32_t previousEndMs = 0;
    for (const auto& value : values) {
        if (!value.isObject()) return {};
        const auto object = value.toObject();
        const auto phoneme = object.value(QStringLiteral("phoneme"));
        const auto offset = object.value(QStringLiteral("offset_ms"));
        const auto duration = object.value(QStringLiteral("duration_ms"));
        if (!phoneme.isString() || !offset.isDouble() || !duration.isDouble()) return {};
        const double start = offset.toDouble(-1.0);
        const double length = duration.toDouble(-1.0);
        if (!std::isfinite(start) || !std::isfinite(length) ||
            start < static_cast<double>(previousEndMs) || start < 0.0 ||
            start > 30000.0 || length <= 0.0 || length > 2000.0 ||
            start + length > 30000.0) return {};
        const auto startMs = static_cast<std::uint32_t>(start);
        const auto durationMs = static_cast<std::uint32_t>(length);
        if (durationMs == 0) return {};
        previousEndMs = startMs + durationMs;
        const QString label = phoneme.toString().trimmed();
        if (label.isEmpty()) return {};
        timings.push_back({label.toUtf8().toStdString(), startMs, durationMs, 1.0F});
    }
    return timings;
}

SynthesisResult read_pcm16_wav(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {false, {}, "Qwen3-TTS worker did not create an audio file."};
    if (file.size() < 44 || file.size() > 50LL * 1024LL * 1024LL) {
        return {false, {}, "Qwen3-TTS WAV size is outside the 44-byte to 50-MB safety limit."};
    }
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
        static_cast<std::uint64_t>(pcmBytes) > static_cast<std::uint64_t>(sampleRate) * 120ULL * 2ULL) {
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
      device_(std::move(device)),
      owner_thread_(QThread::currentThread()),
      worker_context_(new QObject) {
    worker_context_->moveToThread(&worker_thread_);
    worker_thread_.start();
}

Qwen3TtsVoiceEngine::~Qwen3TtsVoiceEngine() {
    if (worker_context_ && worker_thread_.isRunning()) {
        QMetaObject::invokeMethod(worker_context_, [this]() {
            if (process_) {
                const QByteArray shutdown = "{\"command\":\"shutdown\"}\n";
                (void)process_->write(shutdown);
                if (!process_->waitForFinished(5'000)) {
                    process_->kill();
                    process_->waitForFinished(2'000);
                }
                delete process_;
                process_ = nullptr;
            }
            worker_context_->moveToThread(owner_thread_);
        }, Qt::BlockingQueuedConnection);
    }
    worker_thread_.quit();
    worker_thread_.wait();
    delete worker_context_;
    worker_context_ = nullptr;
}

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
    if (request.voice_id != "male" && request.voice_id != "female" &&
        request.voice_id != "vera" && !request.voice_id.empty()) {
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
    const QByteArray json = QJsonDocument(payload).toJson(QJsonDocument::Compact) + '\n';

    SynthesisResult result{false, {}, "Qwen3-TTS worker did not respond."};
    QMutexLocker locker(&request_mutex_);
    const bool invoked = QMetaObject::invokeMethod(worker_context_, [this, json, outputPath, &result]() {
        auto readLine = [this](int timeoutMs) -> QByteArray {
            while (true) {
                const qsizetype newline = stdout_buffer_.indexOf('\n');
                if (newline >= 0) {
                    if (newline > 65'536) return {};
                    const QByteArray line = stdout_buffer_.left(newline).trimmed();
                    stdout_buffer_.remove(0, newline + 1);
                    return line;
                }
                if (!process_ || !process_->waitForReadyRead(timeoutMs)) {
                    if (process_) stdout_buffer_.append(process_->readAllStandardOutput());
                    if (stdout_buffer_.size() > 65'536) return {};
                    const qsizetype finalNewline = stdout_buffer_.indexOf('\n');
                    if (finalNewline >= 0) {
                        if (finalNewline > 65'536) return {};
                        const QByteArray line = stdout_buffer_.left(finalNewline).trimmed();
                        stdout_buffer_.remove(0, finalNewline + 1);
                        return line;
                    }
                    return {};
                }
                stdout_buffer_.append(process_->readAllStandardOutput());
                if (stdout_buffer_.size() > 65'536 && stdout_buffer_.indexOf('\n') < 0)
                    return {};
            }
        };

        if (!process_) {
            process_ = new QProcess;
            process_->setProgram(python_executable_);
            process_->setArguments({worker_script_, QStringLiteral("--model-dir"), model_directory_,
                                    QStringLiteral("--device"), device_});
            process_->setProcessChannelMode(QProcess::SeparateChannels);
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert(QStringLiteral("HF_HUB_OFFLINE"), QStringLiteral("1"));
            environment.insert(QStringLiteral("TRANSFORMERS_OFFLINE"), QStringLiteral("1"));
            process_->setProcessEnvironment(environment);
            process_->start();
            if (!process_->waitForStarted(15'000)) {
                result = {false, {}, "Could not start Qwen3-TTS Python runtime: " +
                    process_->errorString().toStdString()};
                delete process_;
                process_ = nullptr;
                return;
            }
            const auto ready = QJsonDocument::fromJson(readLine(600'000));
            if (!ready.isObject() || !ready.object().value(QStringLiteral("ready")).toBool()) {
                const QString detail = ready.object().value(QStringLiteral("error")).toString();
                const QByteArray stderrOutput = process_->readAllStandardError();
                result = {false, {}, "Qwen3-TTS model initialization failed: " +
                    (!detail.isEmpty() ? detail.toStdString() : stderrOutput.left(1024).toStdString())};
                process_->kill();
                process_->waitForFinished(2'000);
                delete process_;
                process_ = nullptr;
                stdout_buffer_.clear();
                return;
            }
        }

        qint64 written = 0;
        while (written < json.size()) {
            const qint64 accepted = process_->write(json.constData() + written, json.size() - written);
            if (accepted <= 0) {
                result = {false, {}, "Could not send the complete request to the Qwen3-TTS worker."};
                process_->kill();
                process_->waitForFinished(2'000);
                delete process_;
                process_ = nullptr;
                stdout_buffer_.clear();
                return;
            }
            written += accepted;
            if (written < json.size() && process_->bytesToWrite() > 0 &&
                !process_->waitForBytesWritten(15'000)) {
                result = {false, {}, "Timed out while writing the Qwen3-TTS request."};
                process_->kill();
                process_->waitForFinished(2'000);
                delete process_;
                process_ = nullptr;
                stdout_buffer_.clear();
                return;
            }
        }
        if (process_->bytesToWrite() > 0 && !process_->waitForBytesWritten(15'000)) {
            result = {false, {}, "Timed out flushing the Qwen3-TTS request."};
            process_->kill();
            process_->waitForFinished(2'000);
            delete process_;
            process_ = nullptr;
            stdout_buffer_.clear();
            return;
        }
        const QByteArray responseLine = readLine(600'000);
        const auto response = QJsonDocument::fromJson(responseLine);
        if (!response.isObject()) {
            result = {false, {}, "Qwen3-TTS worker timed out or returned an invalid protocol response."};
            if (process_) {
                process_->kill();
                process_->waitForFinished(2'000);
                delete process_;
                process_ = nullptr;
            }
            stdout_buffer_.clear();
            return;
        }
        if (!response.object().value(QStringLiteral("ok")).toBool()) {
            const QString detail = response.object().value(QStringLiteral("error")).toString();
            result = {false, {}, "Qwen3-TTS synthesis failed: " + detail.left(1024).toStdString()};
            return;
        }
        result = read_pcm16_wav(outputPath);
        if (result.success)
            result.phoneme_timings = parse_phoneme_timings(response.object());
    }, Qt::BlockingQueuedConnection);

    if (!invoked) return {false, {}, "Could not dispatch synthesis to the Qwen3-TTS worker thread."};
    return result;
}

} // namespace automind::voice

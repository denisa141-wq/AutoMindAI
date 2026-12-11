#include "speech_recognition_controller.hpp"

#include <QAudioDevice>
#include <QAudioSource>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMediaDevices>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTimer>
#include <QUuid>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>

#include <span>
#include <vector>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

namespace {
constexpr qsizetype kMaxPcmBytes = 96'000 * 2 * 4 * 30;
constexpr int kMaxTranscriptBytes = 16'384;

QString resolvePath(const QString& value, const QString& root) {
    if (value.isEmpty()) return {};
    const QFileInfo info(value);
    return info.isAbsolute() ? info.absoluteFilePath() : QDir(root).absoluteFilePath(value);
}

void appendLe16(QByteArray& out, quint16 value) {
    out.append(static_cast<char>(value & 0xff));
    out.append(static_cast<char>((value >> 8) & 0xff));
}
void appendLe32(QByteArray& out, quint32 value) {
    appendLe16(out, static_cast<quint16>(value & 0xffff));
    appendLe16(out, static_cast<quint16>((value >> 16) & 0xffff));
}
}

SpeechRecognitionController::SpeechRecognitionController(const QString& configPath, QObject* parent)
    : QObject(parent) {
    const QFileInfo configInfo(configPath);
    const QString root = QDir(configInfo.absolutePath()).absoluteFilePath(QStringLiteral(".."));
    QSettings settings(configPath, QSettings::IniFormat);
    sttEnabled_ = settings.value(QStringLiteral("voice.stt.enabled"), true).toBool();
    vadEnabled_ = settings.value(QStringLiteral("voice.stt.vad.enabled"), true).toBool();
    automindai::voice::VoiceActivityConfig vadConfig;
    vadConfig.startConfirmationFrames = static_cast<std::size_t>(
        qBound(1, settings.value(QStringLiteral("voice.stt.vad.start_frames"), 3).toInt(), 10));
    vadConfig.endSilenceFrames = static_cast<std::size_t>(
        qBound(5, settings.value(QStringLiteral("voice.stt.vad.end_silence_frames"), 18).toInt(), 100));
    vadConfig.minimumSpeechFrames = static_cast<std::size_t>(
        qBound(1, settings.value(QStringLiteral("voice.stt.vad.minimum_speech_frames"), 4).toInt(), 100));
    vadDetector_ = automindai::voice::VoiceActivityDetector(vadConfig);
    pythonExecutable_ = settings.value(QStringLiteral("voice.stt.python"), QStringLiteral(".venv-whisper/Scripts/python.exe")).toString();
    pythonExecutable_ = resolvePath(pythonExecutable_, root);
    workerPath_ = resolvePath(settings.value(QStringLiteral("voice.stt.worker"),
        QStringLiteral("tools/whisper_stt_worker.py")).toString(), root);
    modelDirectory_ = resolvePath(settings.value(QStringLiteral("voice.stt.model_dir"),
        QStringLiteral("models/whisper-small")).toString(), root);
    device_ = settings.value(QStringLiteral("voice.stt.device"), QStringLiteral("auto")).toString();
    recordingLimit_ = new QTimer(this);
    recordingLimit_->setSingleShot(true);
    recordingLimit_->setInterval(30'000);
    connect(recordingLimit_, &QTimer::timeout, this, &SpeechRecognitionController::finishCapture);

}

SpeechRecognitionController::~SpeechRecognitionController() {
    cancel();
    if (worker_) {
        worker_->kill();
        worker_->waitForFinished(1500);
    }
}

void SpeechRecognitionController::setStatus(QString status) {
    if (status_ == status) return;
    status_ = std::move(status);
    emit statusChanged();
}

void SpeechRecognitionController::startListening() {
    if (!sttEnabled_) { setStatus(QStringLiteral("Распознавание речи отключено в настройках.")); return; }
    if (listening_ || waitingForWorker_ || transcribing_) return;
    const auto input = QMediaDevices::defaultAudioInput();
    if (input.isNull()) {
        setStatus(QStringLiteral("Микрофон не найден."));
        return;
    }
    captureFormat_ = input.preferredFormat();
    const auto sampleFormat = captureFormat_.sampleFormat();
    if (captureFormat_.sampleRate() < 8'000 || captureFormat_.sampleRate() > 96'000 ||
        captureFormat_.channelCount() < 1 || captureFormat_.channelCount() > 2 ||
        (sampleFormat != QAudioFormat::UInt8 && sampleFormat != QAudioFormat::Int16 &&
         sampleFormat != QAudioFormat::Int32 && sampleFormat != QAudioFormat::Float) ||
        !input.isFormatSupported(captureFormat_)) {
        setStatus(QStringLiteral("Формат микрофона не поддерживается. Требуется PCM 8–96 кГц, 1–2 канала."));
        return;
    }
    if (worker_ && worker_->state() == QProcess::Running) {
        beginCapture();
        return;
    }
    waitingForWorker_ = true;
    emit busyChanged();
    setStatus(QStringLiteral("Запускаю локальное распознавание речи..."));
    ensureWorker();
}

void SpeechRecognitionController::ensureWorker() {
    if (pythonExecutable_.isEmpty() || workerPath_.isEmpty() || modelDirectory_.isEmpty() ||
        !QFileInfo::exists(pythonExecutable_) || !QFileInfo::exists(workerPath_) ||
        !QFileInfo(modelDirectory_).isDir()) {
        waitingForWorker_ = false;
        emit busyChanged();
        setStatus(QStringLiteral("Whisper не настроен. Запустите tools/setup_whisper_stt.ps1 и проверьте voice.stt.*."));
        return;
    }
    worker_ = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("AUTOMINDAI_WHISPER_MODEL"), modelDirectory_);
    env.insert(QStringLiteral("AUTOMINDAI_WHISPER_DEVICE"), device_);
    env.insert(QStringLiteral("AUTOMINDAI_WHISPER_COMPUTE"), QStringLiteral("int8"));
    worker_->setProcessEnvironment(env);
    worker_->setProgram(pythonExecutable_);
    worker_->setArguments({workerPath_});
    connect(worker_, &QProcess::readyReadStandardOutput, this, &SpeechRecognitionController::handleWorkerOutput);
    connect(worker_, &QProcess::readyReadStandardError, this, [this]() {
        if (worker_) {
            const QByteArray error = worker_->readAllStandardError().left(2048);
            if (!error.isEmpty()) qWarning().noquote() << "[Whisper STT]" << QString::fromUtf8(error);
        }
    });
    connect(worker_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        waitingForWorker_ = false;
        emit busyChanged();
        setStatus(QStringLiteral("Не удалось запустить локальный Whisper: ") + worker_->errorString());
    });
    connect(worker_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int code, QProcess::ExitStatus) {
            waitingForWorker_ = false;
            transcribing_ = false;
            emit busyChanged();
            if (listening_) {
                listening_ = false;
                recording_ = false;
                if (audioSource_) {
                    audioSource_->stop();
                    audioSource_->deleteLater();
                    audioSource_ = nullptr;
                }
                audioInput_ = nullptr;
                emit listeningChanged();
            }
            if (audioFile_) {
                const QString path = audioFile_->fileName();
                audioFile_->close(); QFile::remove(path); audioFile_->deleteLater(); audioFile_ = nullptr;
            }
            emit busyChanged();
            setStatus(QStringLiteral("Процесс Whisper завершился (код ") + QString::number(code) + QStringLiteral(")."));
            if (worker_) worker_->deleteLater();
            worker_ = nullptr;
        });
    worker_->start();
}

void SpeechRecognitionController::handleWorkerOutput() {
    if (!worker_) return;
    workerOutput_ += worker_->readAllStandardOutput();
    if (workerOutput_.size() > 32 * 1024) {
        workerOutput_.clear();
        transcribing_ = false;
        emit busyChanged();
        if (audioFile_) {
            const QString path = audioFile_->fileName();
            audioFile_->close(); QFile::remove(path); audioFile_->deleteLater(); audioFile_ = nullptr;
        }
        setStatus(QStringLiteral("Ответ Whisper превышает допустимый размер."));
        return;
    }
    while (true) {
        const qsizetype newline = workerOutput_.indexOf('\n');
        if (newline < 0) break;
        const QByteArray line = workerOutput_.left(newline).trimmed();
        workerOutput_.remove(0, newline + 1);
        QJsonParseError parseError{};
        const auto doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            transcribing_ = false;
            emit busyChanged();
            if (audioFile_) {
                const QString path = audioFile_->fileName();
                audioFile_->close(); QFile::remove(path); audioFile_->deleteLater(); audioFile_ = nullptr;
            }
            setStatus(QStringLiteral("Whisper вернул некорректный ответ."));
            continue;
        }
        const auto object = doc.object();
        if (object.value(QStringLiteral("ready")).toBool()) {
            if (waitingForWorker_) beginCapture();
            continue;
        }
        const QString responseRequestId = object.value(QStringLiteral("request_id")).toString();
        if (responseRequestId.isEmpty() || responseRequestId != activeRequestId_) {
            // A cancelled or superseded transcription must never reach the chat.
            // Startup failures have no request ID and are handled while waiting.
            if (responseRequestId.isEmpty() && waitingForWorker_ &&
                !object.value(QStringLiteral("ok")).toBool()) {
                waitingForWorker_ = false;
                emit busyChanged();
                setStatus(object.value(QStringLiteral("error")).toString(
                    QStringLiteral("Не удалось инициализировать Whisper.")));
            }
            continue;
        }
        activeRequestId_.clear();
        if (!object.value(QStringLiteral("ok")).toBool()) {
            transcribing_ = false;
            emit busyChanged();
            if (audioFile_) {
                const QString path = audioFile_->fileName();
                audioFile_->close(); QFile::remove(path); audioFile_->deleteLater(); audioFile_ = nullptr;
            }
            setStatus(object.value(QStringLiteral("error")).toString(QStringLiteral("Ошибка распознавания речи.")));
            continue;
        }
        transcribing_ = false;
        emit busyChanged();
        const QString transcript = object.value(QStringLiteral("text")).toString().trimmed();
        if (transcript.toUtf8().size() > kMaxTranscriptBytes) {
            if (audioFile_) {
                const QString path = audioFile_->fileName();
                audioFile_->close(); QFile::remove(path); audioFile_->deleteLater(); audioFile_ = nullptr;
            }
            setStatus(QStringLiteral("Распознанный текст превышает допустимый размер."));
            continue;
        }
        if (audioFile_) {
            const QString path = audioFile_->fileName();
            audioFile_->close();
            QFile::remove(path);
            audioFile_->deleteLater();
            audioFile_ = nullptr;
        }
        setStatus(transcript.isEmpty() ? QStringLiteral("Речь не распознана.") : QStringLiteral("Речь распознана."));
        if (!transcript.isEmpty()) emit transcriptReady(transcript);
    }
}

void SpeechRecognitionController::beginCapture() {
    if (!waitingForWorker_ && listening_) return;
    const auto input = QMediaDevices::defaultAudioInput();
    if (input.isNull()) {
        waitingForWorker_ = false;
        emit busyChanged();
        setStatus(QStringLiteral("Микрофон отключён."));
        return;
    }
    audioSource_ = new QAudioSource(input, captureFormat_, this);
    capturedPcm_.clear();
    vadInputBuffer_.clear();
    levelInputBuffer_.clear();
    inputLevel_ = 0.0;
    peakLevel_ = 0.0;
    captureDurationMs_ = 0;
    vadState_ = vadEnabled_ ? QStringLiteral("Ожидание речи") : QStringLiteral("VAD выключен");
    emit diagnosticsChanged();
    vadDetector_.reset();
    audioInput_ = audioSource_->start();
    if (!audioInput_) {
        audioSource_->deleteLater();
        audioSource_ = nullptr;
        waitingForWorker_ = false;
        emit busyChanged();
        setStatus(QStringLiteral("Не удалось открыть микрофон."));
        return;
    }
    connect(audioInput_, &QIODevice::readyRead, this, [this]() {
        if (!audioInput_) return;
        const QByteArray chunk = audioInput_->readAll();
        if (capturedPcm_.size() + chunk.size() > kMaxPcmBytes) {
            finishCapture();
            return;
        }
        capturedPcm_ += chunk;
        const int frameBytes = captureFormat_.bytesPerFrame();
        if (frameBytes > 0 && captureFormat_.sampleRate() > 0) {
            captureDurationMs_ = static_cast<int>(
                (static_cast<qint64>(capturedPcm_.size() / frameBytes) * 1000) /
                captureFormat_.sampleRate());
        }
        updateAudioLevels(chunk);
        if (vadEnabled_) processVadAudio(chunk);
        else emit diagnosticsChanged();
    });
    waitingForWorker_ = false;
    recording_ = true;
    if (!listening_) {
        listening_ = true;
        emit listeningChanged();
        emit busyChanged();
    }
    recordingLimit_->start();
    setStatus(QStringLiteral("Слушаю... Нажмите «Остановить», когда закончите."));
}

void SpeechRecognitionController::stopListening() {
    if (recording_) finishCapture();
}

void SpeechRecognitionController::cancel() {
    recordingLimit_->stop();
    if (audioSource_) {
        audioSource_->stop();
        audioSource_->deleteLater();
        audioSource_ = nullptr;
    }
    audioInput_ = nullptr;
    recording_ = false;
    levelInputBuffer_.clear();
    inputLevel_ = 0.0;
    peakLevel_ = 0.0;
    captureDurationMs_ = 0;
    vadState_ = QStringLiteral("Отменено");
    levelInputBuffer_.clear();
    emit diagnosticsChanged();
    waitingForWorker_ = false;
    transcribing_ = false;
    activeRequestId_.clear();
    capturedPcm_.clear();
    levelInputBuffer_.clear();
    if (audioFile_) {
        const QString path = audioFile_->fileName();
        audioFile_->close();
        QFile::remove(path);
        audioFile_->deleteLater();
        audioFile_ = nullptr;
    }
    if (listening_) {
        listening_ = false;
        emit listeningChanged();
    }
    emit busyChanged();
    setStatus(QStringLiteral("Запись отменена."));
}

bool SpeechRecognitionController::writeWaveFile(const QString& path, const QByteArray& pcm) const {
    if (pcm.isEmpty() || pcm.size() > kMaxPcmBytes || (pcm.size() % 2) != 0) return false;
    QByteArray wav;
    wav.reserve(44 + pcm.size());
    wav.append("RIFF", 4); appendLe32(wav, static_cast<quint32>(36 + pcm.size()));
    wav.append("WAVEfmt ", 8); appendLe32(wav, 16); appendLe16(wav, 1);
    appendLe16(wav, 1); appendLe32(wav, 16'000); appendLe32(wav, 32'000);
    appendLe16(wav, 2); appendLe16(wav, 16); wav.append("data", 4);
    appendLe32(wav, static_cast<quint32>(pcm.size())); wav.append(pcm);
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(wav) == wav.size();
}

QByteArray SpeechRecognitionController::normalizeCapture() const {
    const int rate = captureFormat_.sampleRate();
    const int channels = captureFormat_.channelCount();
    const int bytesPerFrame = captureFormat_.bytesPerFrame();
    const int bytesPerSample = channels > 0 ? bytesPerFrame / channels : 0;
    if (rate <= 0 || channels <= 0 || bytesPerFrame <= 0 || bytesPerSample <= 0 ||
        capturedPcm_.isEmpty() || capturedPcm_.size() % bytesPerFrame != 0)
        return {};
    const std::size_t sourceFrames = static_cast<std::size_t>(capturedPcm_.size() / bytesPerFrame);
    const std::size_t targetFrames = static_cast<std::size_t>(
        std::ceil(static_cast<double>(sourceFrames) * 16'000.0 / rate));
    if (targetFrames == 0 || targetFrames > 16'000U * 30U) return {};
    const auto sample = [this, channels, bytesPerFrame, bytesPerSample](std::size_t frame) {
        double mono = 0.0;
        for (int channel = 0; channel < channels; ++channel) {
            const char* ptr = capturedPcm_.constData() +
                static_cast<qsizetype>(frame * bytesPerFrame + channel * bytesPerSample);
            double value = 0.0;
            switch (captureFormat_.sampleFormat()) {
            case QAudioFormat::UInt8: value = (static_cast<unsigned char>(*ptr) - 128) / 128.0; break;
            case QAudioFormat::Int16: {
                qint16 v{}; std::memcpy(&v, ptr, sizeof(v)); value = static_cast<double>(v) / 32768.0; break;
            }
            case QAudioFormat::Int32: {
                qint32 v{}; std::memcpy(&v, ptr, sizeof(v)); value = static_cast<double>(v) / 2147483648.0; break;
            }
            case QAudioFormat::Float: {
                float v{}; std::memcpy(&v, ptr, sizeof(v)); value = std::isfinite(v) ? v : 0.0; break;
            }
            default: return 0.0;
            }
            mono += value;
        }
        return std::clamp(mono / channels, -1.0, 1.0);
    };
    QByteArray normalized;
    normalized.reserve(static_cast<qsizetype>(targetFrames * 2U));
    for (std::size_t frame = 0; frame < targetFrames; ++frame) {
        const double position = static_cast<double>(frame) * rate / 16'000.0;
        const auto first = std::min(static_cast<std::size_t>(position), sourceFrames - 1);
        const auto second = std::min(first + 1, sourceFrames - 1);
        const double fraction = position - static_cast<double>(first);
        const double value = sample(first) + (sample(second) - sample(first)) * fraction;
        const auto pcm = static_cast<qint16>(std::lround(std::clamp(value, -1.0, 1.0) * 32767.0));
        appendLe16(normalized, static_cast<quint16>(pcm));
    }
    return normalized;
}


void SpeechRecognitionController::updateAudioLevels(const QByteArray& chunk) {
    if (chunk.isEmpty()) return;
    const int channels = captureFormat_.channelCount();
    const int bytesPerFrame = captureFormat_.bytesPerFrame();
    const int bytesPerSample = channels > 0 ? bytesPerFrame / channels : 0;
    if (channels < 1 || channels > 2 || bytesPerFrame <= 0 ||
        bytesPerSample <= 0) {
        inputLevel_ = 0.0;
        peakLevel_ = 0.0;
        return;
    }

    levelInputBuffer_ += chunk;
    const qsizetype completeBytes =
        levelInputBuffer_.size() - (levelInputBuffer_.size() % bytesPerFrame);
    if (completeBytes <= 0) return;

    double sumSquares = 0.0;
    double peak = 0.0;
    std::size_t sampleCount = 0;
    for (qsizetype offset = 0; offset < completeBytes; offset += bytesPerFrame) {
        double mixed = 0.0;
        for (int channel = 0; channel < channels; ++channel) {
            const char* sampleData = levelInputBuffer_.constData() + offset +
                channel * bytesPerSample;
            double value = 0.0;
            switch (captureFormat_.sampleFormat()) {
            case QAudioFormat::UInt8:
                value = (static_cast<unsigned char>(*sampleData) - 128) / 128.0;
                break;
            case QAudioFormat::Int16: {
                qint16 sample{};
                std::memcpy(&sample, sampleData, sizeof(sample));
                value = static_cast<double>(sample) / 32768.0;
                break;
            }
            case QAudioFormat::Int32: {
                qint32 sample{};
                std::memcpy(&sample, sampleData, sizeof(sample));
                value = static_cast<double>(sample) / 2147483648.0;
                break;
            }
            case QAudioFormat::Float: {
                float sample{};
                std::memcpy(&sample, sampleData, sizeof(sample));
                value = std::isfinite(sample) ? sample : 0.0;
                break;
            }
            default:
                levelInputBuffer_.remove(0, completeBytes);
                inputLevel_ = 0.0;
                peakLevel_ = 0.0;
                return;
            }
            mixed += value;
        }
        const double normalized = std::clamp(mixed / channels, -1.0, 1.0);
        sumSquares += normalized * normalized;
        peak = std::max(peak, std::abs(normalized));
        ++sampleCount;
    }
    levelInputBuffer_.remove(0, completeBytes);
    if (sampleCount == 0) return;
    inputLevel_ = std::clamp(
        std::sqrt(sumSquares / static_cast<double>(sampleCount)), 0.0, 1.0);
    peakLevel_ = std::clamp(peak, 0.0, 1.0);
}

void SpeechRecognitionController::processVadAudio(const QByteArray& chunk) {
    if (!recording_ || chunk.isEmpty()) return;
    const int sampleRate = captureFormat_.sampleRate();
    const int channels = captureFormat_.channelCount();
    const int bytesPerFrame = captureFormat_.bytesPerFrame();
    const int bytesPerSample = channels > 0 ? bytesPerFrame / channels : 0;
    const int samplesPerVadFrame = sampleRate / 100; // 10 ms frames
    if (sampleRate < 8'000 || channels < 1 || channels > 2 ||
        bytesPerFrame <= 0 || bytesPerSample <= 0 || samplesPerVadFrame <= 0) {
        vadEnabled_ = false;
        setStatus(QStringLiteral("VAD отключён: неподдерживаемый формат микрофона."));
        return;
    }

    vadInputBuffer_ += chunk;
    const qsizetype vadFrameBytes =
        static_cast<qsizetype>(samplesPerVadFrame) * bytesPerFrame;
    while (vadInputBuffer_.size() >= vadFrameBytes && recording_) {
        std::vector<std::int16_t> mono;
        mono.reserve(static_cast<std::size_t>(samplesPerVadFrame));
        for (int frame = 0; frame < samplesPerVadFrame; ++frame) {
            double mixed = 0.0;
            const char* frameData = vadInputBuffer_.constData() +
                static_cast<qsizetype>(frame) * bytesPerFrame;
            for (int channel = 0; channel < channels; ++channel) {
                const char* sampleData = frameData + channel * bytesPerSample;
                double value = 0.0;
                switch (captureFormat_.sampleFormat()) {
                case QAudioFormat::UInt8:
                    value = (static_cast<unsigned char>(*sampleData) - 128) / 128.0;
                    break;
                case QAudioFormat::Int16: {
                    qint16 sample{};
                    std::memcpy(&sample, sampleData, sizeof(sample));
                    value = static_cast<double>(sample) / 32768.0;
                    break;
                }
                case QAudioFormat::Int32: {
                    qint32 sample{};
                    std::memcpy(&sample, sampleData, sizeof(sample));
                    value = static_cast<double>(sample) / 2147483648.0;
                    break;
                }
                case QAudioFormat::Float: {
                    float sample{};
                    std::memcpy(&sample, sampleData, sizeof(sample));
                    value = std::isfinite(sample) ? sample : 0.0;
                    break;
                }
                default:
                    vadEnabled_ = false;
                    setStatus(QStringLiteral("VAD отключён: формат микрофона не поддерживается."));
                    return;
                }
                mixed += value;
            }
            const double normalized = std::clamp(mixed / channels, -1.0, 1.0);
            mono.push_back(static_cast<std::int16_t>(
                std::lround(normalized * 32767.0)));
        }
        vadInputBuffer_.remove(0, vadFrameBytes);
        const auto event = vadDetector_.processFrame(
            std::span<const std::int16_t>(mono.data(), mono.size()));
        if (event == automindai::voice::VoiceActivityEvent::SpeechStarted) {
            vadState_ = QStringLiteral("Речь обнаружена");
            setStatus(QStringLiteral("Обнаружена речь."));
        } else if (event == automindai::voice::VoiceActivityEvent::SpeechEnded) {
            vadState_ = QStringLiteral("Речь завершена");
            emit diagnosticsChanged();
            setStatus(QStringLiteral("Речь завершена. Распознаю..."));
            finishCapture();
            return;
        } else if (event == automindai::voice::VoiceActivityEvent::None &&
                   vadState_ != QStringLiteral("Речь обнаружена")) {
            vadState_ = QStringLiteral("Ожидание речи");
        }
        emit diagnosticsChanged();
    }
}

void SpeechRecognitionController::finishCapture() {
    if (!recording_) return;
    recordingLimit_->stop();
    if (audioInput_) {
        const QByteArray tail = audioInput_->readAll();
        if (capturedPcm_.size() + tail.size() <= kMaxPcmBytes) capturedPcm_ += tail;
    }
    if (audioSource_) {
        audioSource_->stop();
        audioSource_->deleteLater();
        audioSource_ = nullptr;
    }
    audioInput_ = nullptr;
    recording_ = false;
    inputLevel_ = 0.0;
    peakLevel_ = 0.0;
    emit diagnosticsChanged();
    if (listening_) {
        listening_ = false;
        emit listeningChanged();
        emit busyChanged();
    }
    if (capturedPcm_.size() < 3200) {
        capturedPcm_.clear();
        setStatus(QStringLiteral("Слишком короткая запись."));
        return;
    }
    const QByteArray normalizedPcm = normalizeCapture();
    if (normalizedPcm.size() < 3200) {
        capturedPcm_.clear();
        setStatus(QStringLiteral("Не удалось преобразовать аудиоформат микрофона."));
        return;
    }
    audioFile_ = new QTemporaryFile(QDir::tempPath() + QStringLiteral("/automindai-stt-XXXXXX"), this);
    audioFile_->setAutoRemove(false);
    if (!audioFile_->open()) {
        setStatus(QStringLiteral("Не удалось создать временную аудиозапись."));
        audioFile_->deleteLater(); audioFile_ = nullptr; capturedPcm_.clear();
        return;
    }
    const QString wavPath = audioFile_->fileName();
    audioFile_->close();
    if (!writeWaveFile(wavPath, normalizedPcm)) {
        setStatus(QStringLiteral("Не удалось записать временную аудиозапись."));
        QFile::remove(wavPath); audioFile_->deleteLater(); audioFile_ = nullptr; capturedPcm_.clear();
        return;
    }
    capturedPcm_.clear();
    if (!worker_ || worker_->state() != QProcess::Running) {
        const QString path = audioFile_->fileName();
        audioFile_->close(); QFile::remove(path); audioFile_->deleteLater(); audioFile_ = nullptr;
        setStatus(QStringLiteral("Процесс Whisper недоступен."));
        return;
    }
    activeRequestId_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QJsonObject request{{QStringLiteral("command"), QStringLiteral("transcribe")},
                              {QStringLiteral("request_id"), activeRequestId_},
                              {QStringLiteral("wav_path"), wavPath}};
    transcribing_ = true;
    emit busyChanged();
    const QByteArray payload = QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    if (worker_->write(payload) != payload.size()) {
        transcribing_ = false; emit busyChanged();
        const QString path = audioFile_->fileName();
        audioFile_->close(); QFile::remove(path); audioFile_->deleteLater(); audioFile_ = nullptr;
        setStatus(QStringLiteral("Не удалось передать запись в Whisper."));
        return;
    }
    setStatus(QStringLiteral("Распознаю речь..."));
}

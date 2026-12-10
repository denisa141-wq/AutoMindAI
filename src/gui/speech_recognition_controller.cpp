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
#include <QJsonDocument>
#include <QJsonObject>
#include <QDebug>

#include <algorithm>
#include <utility>

namespace {
constexpr qsizetype kMaxPcmBytes = 16'000 * 2 * 30;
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

    captureFormat_.setSampleRate(16'000);
    captureFormat_.setChannelCount(1);
    captureFormat_.setSampleFormat(QAudioFormat::Int16);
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
    if (listening_) return;
    const auto input = QMediaDevices::defaultAudioInput();
    if (input.isNull()) {
        setStatus(QStringLiteral("Микрофон не найден."));
        return;
    }
    if (!input.isFormatSupported(captureFormat_)) {
        setStatus(QStringLiteral("Микрофон не поддерживает PCM 16 кГц, mono. Выберите совместимое устройство."));
        return;
    }
    if (worker_ && worker_->state() == QProcess::Running) {
        beginCapture();
        return;
    }
    waitingForWorker_ = true;
    setStatus(QStringLiteral("Запускаю локальное распознавание речи..."));
    ensureWorker();
}

void SpeechRecognitionController::ensureWorker() {
    if (pythonExecutable_.isEmpty() || workerPath_.isEmpty() || modelDirectory_.isEmpty() ||
        !QFileInfo::exists(pythonExecutable_) || !QFileInfo::exists(workerPath_) ||
        !QFileInfo(modelDirectory_).isDir()) {
        waitingForWorker_ = false;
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
        setStatus(QStringLiteral("Не удалось запустить локальный Whisper: ") + worker_->errorString());
    });
    connect(worker_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
        [this](int code, QProcess::ExitStatus) {
            waitingForWorker_ = false;
            if (listening_) {
                listening_ = false;
                recording_ = false;
                if (audioSource_) audioSource_->stop();
                emit listeningChanged();
            }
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
            setStatus(QStringLiteral("Whisper вернул некорректный ответ."));
            continue;
        }
        const auto object = doc.object();
        if (object.value(QStringLiteral("ready")).toBool()) {
            if (waitingForWorker_) beginCapture();
            continue;
        }
        if (!object.value(QStringLiteral("ok")).toBool()) {
            audioFile_ = nullptr;
            setStatus(object.value(QStringLiteral("error")).toString(QStringLiteral("Ошибка распознавания речи.")));
            continue;
        }
        const QString transcript = object.value(QStringLiteral("text")).toString().trimmed();
        if (transcript.toUtf8().size() > kMaxTranscriptBytes) {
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
        setStatus(QStringLiteral("Микрофон отключён."));
        return;
    }
    audioSource_ = new QAudioSource(input, captureFormat_, this);
    capturedPcm_.clear();
    audioInput_ = audioSource_->start();
    if (!audioInput_) {
        audioSource_->deleteLater();
        audioSource_ = nullptr;
        waitingForWorker_ = false;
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
    });
    waitingForWorker_ = false;
    recording_ = true;
    if (!listening_) {
        listening_ = true;
        emit listeningChanged();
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
    waitingForWorker_ = false;
    capturedPcm_.clear();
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

void SpeechRecognitionController::finishCapture() {
    if (!recording_) return;
    recordingLimit_->stop();
    if (audioSource_) {
        audioSource_->stop();
        audioSource_->deleteLater();
        audioSource_ = nullptr;
    }
    audioInput_ = nullptr;
    recording_ = false;
    if (listening_) {
        listening_ = false;
        emit listeningChanged();
    }
    if (capturedPcm_.size() < 3200) {
        capturedPcm_.clear();
        setStatus(QStringLiteral("Слишком короткая запись."));
        return;
    }
    audioFile_ = new QTemporaryFile(QDir::tempPath() + QStringLiteral("/automindai-stt-XXXXXX.wav"), this);
    audioFile_->setAutoRemove(false);
    if (!audioFile_->open() || !writeWaveFile(audioFile_->fileName(), capturedPcm_)) {
        setStatus(QStringLiteral("Не удалось сохранить временную аудиозапись."));
        audioFile_->deleteLater();
        audioFile_ = nullptr;
        capturedPcm_.clear();
        return;
    }
    const QString wavPath = audioFile_->fileName();
    audioFile_->close();
    capturedPcm_.clear();
    if (!worker_ || worker_->state() != QProcess::Running) {
        setStatus(QStringLiteral("Процесс Whisper недоступен."));
        return;
    }
    const QJsonObject request{{QStringLiteral("command"), QStringLiteral("transcribe")},
                              {QStringLiteral("wav_path"), wavPath}};
    worker_->write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    setStatus(QStringLiteral("Распознаю речь..."));
}

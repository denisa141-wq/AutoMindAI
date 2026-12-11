#pragma once

#include <QAudioFormat>
#include <QByteArray>
#include <QObject>
#include <QString>

#include "voice/voice_activity_detector.hpp"

#include <vector>

class QAudioSource;
class QIODevice;
class QProcess;
class QTemporaryFile;
class QTimer;

class SpeechRecognitionController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit SpeechRecognitionController(const QString& configPath, QObject* parent = nullptr);
    ~SpeechRecognitionController() override;

    [[nodiscard]] bool listening() const noexcept { return listening_; }
    [[nodiscard]] bool busy() const noexcept { return listening_ || waitingForWorker_ || transcribing_; }
    [[nodiscard]] QString status() const { return status_; }

    Q_INVOKABLE void startListening();
    Q_INVOKABLE void stopListening();
    Q_INVOKABLE void cancel();

signals:
    void listeningChanged();
    void busyChanged();
    void statusChanged();
    void transcriptReady(const QString& text);

private:
    void setStatus(QString status);
    void ensureWorker();
    void beginCapture();
    void finishCapture();
    void handleWorkerOutput();
    void processVadAudio(const QByteArray& chunk);
    bool writeWaveFile(const QString& path, const QByteArray& pcm) const;
    [[nodiscard]] QByteArray normalizeCapture() const;

    QString pythonExecutable_;
    QString workerPath_;
    QString modelDirectory_;
    QString device_;
    QString activeRequestId_;
    QAudioFormat captureFormat_;
    QAudioSource* audioSource_{nullptr};
    QIODevice* audioInput_{nullptr};
    QProcess* worker_{nullptr};
    QTemporaryFile* audioFile_{nullptr};
    QTimer* recordingLimit_{nullptr};
    QByteArray capturedPcm_;
    QByteArray workerOutput_;
    QByteArray vadInputBuffer_;
    automindai::voice::VoiceActivityDetector vadDetector_;
    bool vadEnabled_{true};
    bool listening_{false};
    bool sttEnabled_{true};
    bool waitingForWorker_{false};
    bool transcribing_{false};
    bool recording_{false};
    QString status_;
};

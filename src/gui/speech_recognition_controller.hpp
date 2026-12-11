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
    Q_PROPERTY(qreal inputLevel READ inputLevel NOTIFY diagnosticsChanged)
    Q_PROPERTY(qreal peakLevel READ peakLevel NOTIFY diagnosticsChanged)
    Q_PROPERTY(int captureDurationMs READ captureDurationMs NOTIFY diagnosticsChanged)
    Q_PROPERTY(QString vadState READ vadState NOTIFY diagnosticsChanged)

public:
    explicit SpeechRecognitionController(const QString& configPath, QObject* parent = nullptr);
    ~SpeechRecognitionController() override;

    [[nodiscard]] bool listening() const noexcept { return listening_; }
    [[nodiscard]] bool busy() const noexcept { return listening_ || waitingForWorker_ || transcribing_; }
    [[nodiscard]] QString status() const { return status_; }
    [[nodiscard]] qreal inputLevel() const noexcept { return inputLevel_; }
    [[nodiscard]] qreal peakLevel() const noexcept { return peakLevel_; }
    [[nodiscard]] int captureDurationMs() const noexcept { return captureDurationMs_; }
    [[nodiscard]] QString vadState() const { return vadState_; }

    Q_INVOKABLE void startListening();
    Q_INVOKABLE void stopListening();
    Q_INVOKABLE void cancel();

signals:
    void listeningChanged();
    void busyChanged();
    void statusChanged();
    void diagnosticsChanged();
    void transcriptReady(const QString& text);

private:
    void setStatus(QString status);
    void ensureWorker();
    void beginCapture();
    void finishCapture();
    void handleWorkerOutput();
    void updateAudioLevels(const QByteArray& chunk);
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
    QByteArray levelInputBuffer_;
    automindai::voice::VoiceActivityDetector vadDetector_;
    bool vadEnabled_{true};
    bool listening_{false};
    bool sttEnabled_{true};
    bool waitingForWorker_{false};
    bool transcribing_{false};
    bool recording_{false};
    QString status_;
    qreal inputLevel_{0.0};
    qreal peakLevel_{0.0};
    int captureDurationMs_{0};
    QString vadState_{QStringLiteral("Ожидание")};
};

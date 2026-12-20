#pragma once

#include <QObject>
#include <QString>
#include <QHash>
#include <QSet>

class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

namespace automind::learning {

struct TrainingRequest final {
    QString mode{QStringLiteral("sft")};
    QString datasetPath;
    QString baseModel{QStringLiteral("Qwen/Qwen2.5-0.5B-Instruct")};
    bool useQLoRA{false};
    int epochs{1};
    double learningRate{2.0e-4};
    int loraRank{16};
};

class TrainingOrchestrator final : public QObject {
    Q_OBJECT
public:
    explicit TrainingOrchestrator(QObject* parent = nullptr);
    ~TrainingOrchestrator() override;

    [[nodiscard]] bool setGatewayUrl(const QString& url);
    [[nodiscard]] bool setApiKey(const QString& key);
    [[nodiscard]] QString gatewayUrl() const;

    [[nodiscard]] static bool isAllowedGatewayUrl(const QString& url);
    [[nodiscard]] static bool validateRequest(const TrainingRequest& request,
                                               QString* error = nullptr);
    [[nodiscard]] static bool isValidCandidateVersion(const QString& version);

    void startTraining(const TrainingRequest& request);

signals:
    void jobQueued(const QString& id);
    void jobProgress(const QString& id, const QString& status, int progress);
    void jobFinished(const QString& id, const QString& version);
    void jobFailed(const QString& id, const QString& error);

private:
    void pollJobStatus(const QString& jobId);
    void stopPolling(const QString& jobId);
    void failReply(QNetworkReply* reply, const QString& context,
                   const QString& jobId = {});

    QNetworkAccessManager* network_{nullptr};
    QString gatewayUrl_{QStringLiteral("http://127.0.0.1:8765")};
    QString apiKey_;
    QHash<QString, QTimer*> timers_;
    QSet<QString> polling_;
    QSet<QNetworkReply*> activeReplies_;
};

} // namespace automind::learning

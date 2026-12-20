#pragma once

#include "learning/learning_control.hpp"
#include "learning/training_orchestrator.hpp"

#include <QObject>
#include <QString>
#include <QVariantList>

class LearningController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY stateChanged)
    Q_PROPERTY(QString quotaDescription READ quotaDescription CONSTANT)
    Q_PROPERTY(QVariantList pendingApprovals READ pendingApprovals NOTIFY approvalsChanged)

public:
    explicit LearningController(QString configPath, QObject* parent = nullptr);

    bool enabled() const noexcept;
    QString status() const;
    QString quotaDescription() const;
    QVariantList pendingApprovals() const;

    Q_INVOKABLE bool setEnabled(bool enabled);
    Q_INVOKABLE QString proposeChange(int kind, const QString& summary);
    Q_INVOKABLE bool approveChange(const QString& id);
    Q_INVOKABLE bool rejectChange(const QString& id);
    Q_INVOKABLE bool setTrainingGatewayUrl(const QString& url);
    Q_INVOKABLE bool setTrainingApiKey(const QString& key);
    Q_INVOKABLE void startTraining(const QString& mode, const QString& datasetPath,
                                   const QString& baseModel, bool useQLoRA,
                                   int epochs, double learningRate, int loraRank);

signals:
    void stateChanged();
    void approvalsChanged();
    void trainingJobQueued(const QString& id);
    void trainingJobProgress(const QString& id, const QString& status, int progress);
    void trainingJobFinished(const QString& id, const QString& version);
    void trainingJobFailed(const QString& id, const QString& error);

private:
    void persistEnabled();
    void persistApprovals();
    QString settingsPath_;
    bool enabled_{false};
    automind::learning::CreatorApprovalQueue approvals_;
    automind::learning::TrainingOrchestrator* trainingOrchestrator_{nullptr};
};

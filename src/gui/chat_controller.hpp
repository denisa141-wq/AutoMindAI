#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QDateTime>
#include <QTimer>

#include "ai/local_knowledge_store.hpp"
#include "ai/conversation_turn_coordinator.hpp"
#include "ai/memory_reconciler.hpp"
#include "runtime/resource_governor.hpp"
#include "runtime/platform_hardware.hpp"
#include "runtime/resource_task_scheduler.hpp"
#include "learning/background_job_service.hpp"
#include "devagent_control_client.hpp"

namespace automind::learning::apsds { class PlanningEngine; class JobBridge; class DevAgentApsdsClient; }
namespace automind::ai { class PersistentVectorIndex; class KnowledgeGraph; }

#include <stop_token>
#include <cstdint>
#include <memory>
#include <functional>
#include <utility>
#include <vector>

class QThread;
class QEvent;

namespace automind::ai { class ConversationEngine; class HybridModelProvider; }

class ChatController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool configured READ configured CONSTANT)
    Q_PROPERTY(bool cloudFallbackEnabled READ cloudFallbackEnabled NOTIFY providerSettingsChanged)
    Q_PROPERTY(bool cloudFallbackAvailable READ cloudFallbackAvailable CONSTANT)
    Q_PROPERTY(QString interactionMode READ interactionMode NOTIFY interactionModeChanged)
    Q_PROPERTY(bool automaticMode READ automaticMode NOTIFY interactionModeChanged)
    Q_PROPERTY(bool devAgentConfigured READ devAgentConfigured CONSTANT)
    Q_PROPERTY(bool devAgentBusy READ devAgentBusy NOTIFY devAgentStateChanged)
    Q_PROPERTY(QString devAgentStatus READ devAgentStatus NOTIFY devAgentStateChanged)

public:
    explicit ChatController(QString configPath, QObject* parent = nullptr);
    ~ChatController() override;

    QVariantList messages() const;
    QString status() const;
    bool busy() const;
    bool configured() const;
    bool cloudFallbackEnabled() const;
    bool cloudFallbackAvailable() const;
    QString interactionMode() const;
    bool automaticMode() const;
    bool devAgentConfigured() const noexcept;
    bool devAgentBusy() const noexcept;
    QString devAgentStatus() const;

    Q_INVOKABLE void sendMessage(const QString& message);
    Q_INVOKABLE void cancelCurrentTurn();
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void setInteractionMode(const QString& mode);
    Q_INVOKABLE bool setCloudFallbackEnabled(bool enabled);
    Q_INVOKABLE bool checkDevAgent();
    Q_INVOKABLE bool listDevAgentGoals();
    Q_INVOKABLE bool authorizeDevAgentStep(const QString& goalId, const QString& stepId);
    Q_INVOKABLE bool reconcileDevAgentEngineeringGoal(const QString& goalId);
    Q_INVOKABLE bool requestDevAgentWorkspaceAudit();
    Q_INVOKABLE bool submitDevAgentEngineeringGoal(
        const QString& goalId, const QString& title, int priority,
        const QString& evidenceSource, const QString& evidence,
        const QString& stepId, const QString& stepDescription);
    Q_INVOKABLE QVariantList memoryRecords(const QString& query = QString()) const;
    Q_INVOKABLE bool saveMemoryRecord(const QString& id, const QString& title, const QString& content, bool userApproved);
    Q_INVOKABLE bool deleteMemoryRecord(const QString& id, bool userConfirmed);
    Q_INVOKABLE QVariantList pendingMemoryCandidates() const;
    Q_INVOKABLE bool approveMemoryCandidate(const QString& id);
    Q_INVOKABLE bool rejectMemoryCandidate(const QString& id);

signals:
    void messagesChanged();
    void statusChanged();
    void busyChanged();
    void interactionModeChanged();
    void providerSettingsChanged();
    void assistantResponseReceived(const QString& response);
    void assistantResponseCancelled();
    void memoryRecordsChanged();
    void memoryCandidatesChanged();
    void devAgentStateChanged();
    void devAgentOperationFinished(const QString& operation, bool success, const QString& output);

private:
    void setStatus(QString value);
    void setBusy(bool value);
    bool loadHistory();
    bool saveHistory() const;
    void restoreEngineHistory();
    bool eventFilter(QObject* watched, QEvent* event) override;
    void publishRuntimeHeartbeat(bool shuttingDown = false, bool refreshResources = true);
    void initializeSelfEvolutionMaintenance();
    void initializeDevAgentApsdsIntegration();
    bool startDevAgentApsdsOperation(
        QString operation, std::function<std::pair<bool, QString>()> work);

    std::shared_ptr<automind::ai::ConversationEngine> engine_;
    std::shared_ptr<automind::ai::HybridModelProvider> hybridProvider_;
    automind::runtime::PlatformHardwareMonitor hardwareMonitor_;
    automind::runtime::ResourceGovernor resourceGovernor_;
    automind::runtime::ResourceTaskScheduler taskScheduler_;
    std::unique_ptr<automind::learning::BackgroundJobStore> backgroundJobStore_;
    std::unique_ptr<automind::learning::BackgroundJobService> backgroundJobService_;
    std::unique_ptr<DevAgentControlClient> devAgentClient_;
    std::unique_ptr<automind::learning::apsds::DevAgentApsdsClient> devAgentApsdsClient_;
    std::unique_ptr<automind::learning::apsds::PlanningEngine> devAgentApsdsPlanner_;
    std::unique_ptr<automind::learning::apsds::JobBridge> devAgentApsdsBridge_;
    QString devAgentStatus_;
    std::shared_ptr<automind::ai::LocalKnowledgeStore> knowledgeStore_;
    std::shared_ptr<automind::ai::PersistentVectorIndex> vectorIndex_;
    std::shared_ptr<automind::ai::KnowledgeGraph> knowledgeGraph_;
    std::unique_ptr<automind::learning::apsds::PlanningEngine> apsdsPlanner_;
    std::unique_ptr<automind::learning::apsds::JobBridge> apsdsJobBridge_;
    bool semanticEmbeddingLocal_{false};
    bool semanticIndexReady_{false};
    QDateTime runtimeResourceObservedAt_;
    automind::runtime::ResourcePressure runtimeResourcePressureValue_{
        automind::runtime::ResourcePressure::Normal};
    bool runtimeResourceSnapshotValid_{false};
    bool runtimeHeavyTasksAllowed_{false};
    bool localModelIsOnnx_{false};
    bool localModelUsesGpu_{false};
    std::uint64_t localModelMemoryEstimateMb_{0U};
    struct PendingMemoryEntry {
        QString id;
        automind::ai::MemoryCandidate candidate;
        automind::ai::MemoryProposal proposal;
    };
    std::shared_ptr<automind::ai::LocalKnowledgeStore> memoryStore_;
    std::vector<PendingMemoryEntry> pendingMemoryCandidates_;
    QString memoryRevisionPath_;
    QVariantList messages_;
    QString status_;
    QString historyPath_;
    QString configPath_;
    QString runtimeStateDirectory_;
    QDateTime lastUserInteraction_;
    QTimer runtimeHeartbeatTimer_;
    QString runtimeResourcePressure_{QStringLiteral("unknown")};
    QString userSettingsPath_;
    bool cloudFallbackEnabled_{false};
    bool cloudProviderAvailable_{false};
    QPointer<QThread> thread_;
    QPointer<QThread> devAgentThread_;
    bool devAgentApsdsBusy_{false};
    automind::ai::ConversationTurnCoordinator turnCoordinator_;
    std::shared_ptr<std::stop_source> activeCancellation_;
    QString activeTurnId_;
    QString pendingUserMessage_;
    bool busy_{false};
    bool configured_{false};
};


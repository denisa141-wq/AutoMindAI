#include "learning_controller.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QVariantMap>

#include <utility>

LearningController::LearningController(QString configPath, QObject* parent)
    : QObject(parent) {
    trainingOrchestrator_ = new automind::learning::TrainingOrchestrator(this);
    connect(trainingOrchestrator_, &automind::learning::TrainingOrchestrator::jobQueued,
            this, &LearningController::trainingJobQueued);
    connect(trainingOrchestrator_, &automind::learning::TrainingOrchestrator::jobProgress,
            this, &LearningController::trainingJobProgress);
    connect(trainingOrchestrator_, &automind::learning::TrainingOrchestrator::jobFinished,
            this, &LearningController::trainingJobFinished);
    connect(trainingOrchestrator_, &automind::learning::TrainingOrchestrator::jobFailed,
            this, &LearningController::trainingJobFailed);
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (!appData.isEmpty()) {
        QDir().mkpath(appData);
        settingsPath_ = QDir(appData).filePath(QStringLiteral("learning-settings.ini"));
    } else {
        settingsPath_ = QFileInfo(configPath).absoluteDir().filePath(
            QStringLiteral("learning-settings.ini"));
    }
    QSettings settings(settingsPath_, QSettings::IniFormat);
    enabled_ = settings.value(QStringLiteral("learning.enabled"), false).toBool();

    std::vector<automind::learning::ApprovalProposal> restored;
    const int count = settings.beginReadArray(QStringLiteral("learning.approvals"));
    if (count <= 1000) {
        restored.reserve(static_cast<std::size_t>(count));
        for (int i = 0; i < count; ++i) {
            settings.setArrayIndex(i);
            const int kind = settings.value(QStringLiteral("kind"), -1).toInt();
            const int state = settings.value(QStringLiteral("state"), -1).toInt();
            const QString summary = settings.value(QStringLiteral("summary")).toString();
            if (kind < 0 || kind > static_cast<int>(
                    automind::learning::ChangeKind::MergeOrRelease) ||
                state < 0 || state > static_cast<int>(
                    automind::learning::ApprovalState::Cancelled) ||
                summary.isEmpty() || summary.size() > 4096) {
                restored.clear();
                break;
            }
            restored.push_back({
                settings.value(QStringLiteral("id")).toString().toStdString(),
                static_cast<automind::learning::ChangeKind>(kind),
                summary.toStdString(),
                static_cast<automind::learning::ApprovalState>(state)
            });
        }
    }
    settings.endArray();
    (void)approvals_.restore(restored);
}

bool LearningController::enabled() const noexcept { return enabled_; }

QString LearningController::status() const {
    return enabled_
        ? QStringLiteral("Обучение разрешено. Python Training Gateway подключается отдельно по loopback; запуск модели не подтверждён.")
        : QStringLiteral("Обучение приостановлено. Запуск SFT/DPO заблокирован до явного включения.");
}

QString LearningController::quotaDescription() const {
    return QStringLiteral("Начальная квота: 2 ГиБ. Сейчас действует только политика квоты; "
                          "изоляция процессов и жёсткое ограничение диска ещё не подключены.");
}

QVariantList LearningController::pendingApprovals() const {
    QVariantList result;
    for (const auto& proposal : approvals_.pending()) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), QString::fromStdString(proposal.id));
        item.insert(QStringLiteral("summary"), QString::fromStdString(proposal.summary));
        item.insert(QStringLiteral("kind"), static_cast<int>(proposal.kind));
        result.push_back(item);
    }
    return result;
}

bool LearningController::setEnabled(bool enabled) {
    if (enabled_ == enabled) return true;
    enabled_ = enabled;
    persistEnabled();
    emit stateChanged();
    return true;
}

QString LearningController::proposeChange(int kind, const QString& summary) {
    if (kind < 0 || kind > static_cast<int>(
            automind::learning::ChangeKind::MergeOrRelease)) return {};
    const auto id = approvals_.submit(
        static_cast<automind::learning::ChangeKind>(kind), summary.trimmed().toStdString());
    if (!id) return {};
    persistApprovals();
    emit approvalsChanged();
    return QString::fromStdString(*id);
}

bool LearningController::approveChange(const QString& id) {
    if (!approvals_.resolve(id.toStdString(),
            automind::learning::ApprovalState::Approved)) return false;
    persistApprovals();
    emit approvalsChanged();
    return true;
}

bool LearningController::rejectChange(const QString& id) {
    if (!approvals_.resolve(id.toStdString(),
            automind::learning::ApprovalState::Rejected)) return false;
    persistApprovals();
    emit approvalsChanged();
    return true;
}

void LearningController::persistEnabled() {
    if (settingsPath_.isEmpty()) return;
    QSettings settings(settingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("learning.enabled"), enabled_);
    settings.sync();
}

void LearningController::persistApprovals() {
    if (settingsPath_.isEmpty()) return;
    QSettings settings(settingsPath_, QSettings::IniFormat);
    const auto proposals = approvals_.all();
    settings.beginWriteArray(QStringLiteral("learning.approvals"),
                             static_cast<int>(proposals.size()));
    for (int i = 0; i < static_cast<int>(proposals.size()); ++i) {
        settings.setArrayIndex(i);
        const auto& proposal = proposals[static_cast<std::size_t>(i)];
        settings.setValue(QStringLiteral("id"), QString::fromStdString(proposal.id));
        settings.setValue(QStringLiteral("kind"), static_cast<int>(proposal.kind));
        settings.setValue(QStringLiteral("summary"), QString::fromStdString(proposal.summary));
        settings.setValue(QStringLiteral("state"), static_cast<int>(proposal.state));
    }
    settings.endArray();
    settings.sync();
}

bool LearningController::setTrainingGatewayUrl(const QString& url) {
    return trainingOrchestrator_ && trainingOrchestrator_->setGatewayUrl(url);
}

bool LearningController::setTrainingApiKey(const QString& key) {
    return trainingOrchestrator_ && trainingOrchestrator_->setApiKey(key);
}

void LearningController::startTraining(const QString& mode, const QString& datasetPath,
                                       const QString& baseModel, bool useQLoRA,
                                       int epochs, double learningRate, int loraRank) {
    if (!enabled_) {
        emit trainingJobFailed({}, QStringLiteral("Learning is disabled in AutoMindAI settings"));
        return;
    }
    if (!trainingOrchestrator_) {
        emit trainingJobFailed({}, QStringLiteral("Training orchestrator is unavailable"));
        return;
    }
    automind::learning::TrainingRequest request;
    request.mode = mode;
    request.datasetPath = datasetPath;
    request.baseModel = baseModel;
    request.useQLoRA = useQLoRA;
    request.epochs = epochs;
    request.learningRate = learningRate;
    request.loraRank = loraRank;
    trainingOrchestrator_->startTraining(request);
}

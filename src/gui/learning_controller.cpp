#include "learning_controller.hpp"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QVariantMap>

#include <utility>

LearningController::LearningController(QString configPath, QObject* parent)
    : QObject(parent) {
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
}

bool LearningController::enabled() const noexcept { return enabled_; }

QString LearningController::status() const {
    return enabled_
        ? QStringLiteral("Обучение разрешено; исполнитель фоновых заданий ещё не подключён.")
        : QStringLiteral("Обучение приостановлено. Исследование и фоновые задания выключены.");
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
    emit approvalsChanged();
    return QString::fromStdString(*id);
}

bool LearningController::approveChange(const QString& id) {
    if (!approvals_.resolve(id.toStdString(),
            automind::learning::ApprovalState::Approved)) return false;
    emit approvalsChanged();
    return true;
}

bool LearningController::rejectChange(const QString& id) {
    if (!approvals_.resolve(id.toStdString(),
            automind::learning::ApprovalState::Rejected)) return false;
    emit approvalsChanged();
    return true;
}

void LearningController::persistEnabled() {
    if (settingsPath_.isEmpty()) return;
    QSettings settings(settingsPath_, QSettings::IniFormat);
    settings.setValue(QStringLiteral("learning.enabled"), enabled_);
    settings.sync();
}

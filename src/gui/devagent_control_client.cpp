#include "devagent_control_client.hpp"

#include <QFileInfo>
#include <QRegularExpression>

#include <utility>

namespace {
constexpr qsizetype kMaxOutputBytes = 64 * 1024;
constexpr int kOperationTimeoutMs = 10000;
}

DevAgentControlClient::DevAgentControlClient(
    QString executable, QString controlSocket, QObject* parent)
    : QObject(parent), controlSocket_(std::move(controlSocket)) {
    const QFileInfo binaryInfo(std::move(executable));
    if (binaryInfo.isFile() && binaryInfo.isExecutable() &&
        !binaryInfo.isSymLink()) {
        executable_ = binaryInfo.canonicalFilePath();
    }
    connect(&process_, &QProcess::readyReadStandardOutput,
            this, &DevAgentControlClient::collectOutput);
    connect(&process_, &QProcess::readyReadStandardError,
            this, &DevAgentControlClient::collectOutput);
    connect(&process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, &DevAgentControlClient::processFinished);
    connect(&process_, &QProcess::errorOccurred,
            this, &DevAgentControlClient::processError);
    timeout_.setSingleShot(true);
    timeout_.setInterval(kOperationTimeoutMs);
    connect(&timeout_, &QTimer::timeout,
            this, &DevAgentControlClient::handleTimeout);
}

bool DevAgentControlClient::configured() const noexcept {
    return !executable_.isEmpty() && !controlSocket_.trimmed().isEmpty();
}

bool DevAgentControlClient::busy() const noexcept { return active_; }

bool DevAgentControlClient::validIdentifier(const QString& value) {
    static const QRegularExpression pattern(
        QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9._-]{0,126}\\z"));
    return pattern.match(value).hasMatch();
}

bool DevAgentControlClient::validText(const QString& value, qsizetype maxUtf8Bytes) {
    if (value.trimmed().isEmpty() || value.toUtf8().size() > maxUtf8Bytes)
        return false;
    for (const QChar ch : value) {
        if (ch.isNull() || ch.category() == QChar::Other_Control)
            return false;
    }
    return true;
}

bool DevAgentControlClient::requestStatus() {
    return startOperation(QStringLiteral("status"),
        {QStringLiteral("status"), QStringLiteral("--control-socket"), controlSocket_});
}

bool DevAgentControlClient::requestGoals() {
    return startOperation(QStringLiteral("goals"),
        {QStringLiteral("goals"), QStringLiteral("--control-socket"), controlSocket_});
}

bool DevAgentControlClient::authorizeStep(const QString& goalId, const QString& stepId) {
    if (!validIdentifier(goalId) || !validIdentifier(stepId)) {
        emit operationFinished(QStringLiteral("authorize"), false,
            QStringLiteral("Invalid goal or step identifier"));
        return false;
    }
    return startOperation(QStringLiteral("authorize"),
        {QStringLiteral("authorize"), QStringLiteral("--id"), goalId,
         QStringLiteral("--type"), stepId, QStringLiteral("--control-socket"), controlSocket_});
}

bool DevAgentControlClient::submitEngineeringGoal(
    const QString& goalId, const QString& title, int priority,
    const QString& evidenceSource, const QString& evidence,
    const QString& stepId, const QString& stepDescription) {
    if (!validIdentifier(goalId) || !validIdentifier(stepId) ||
        !validText(title, 512) || !validText(evidenceSource, 512) ||
        !validText(evidence, 4096) || !validText(stepDescription, 2048) ||
        priority < 0 || priority > 100) {
        emit operationFinished(QStringLiteral("goal-submit"), false,
            QStringLiteral("Invalid or oversized APSDS proposal fields"));
        return false;
    }
    return startOperation(QStringLiteral("goal-submit"),
        {QStringLiteral("goal-submit"), QStringLiteral("--id"), goalId,
         QStringLiteral("--type"), QStringLiteral("engineering"),
         QStringLiteral("--title"), title,
         QStringLiteral("--goal-priority"), QString::number(priority),
         QStringLiteral("--resources"), QStringLiteral("1"),
         QStringLiteral("--risk"), QStringLiteral("internal"),
         QStringLiteral("--evidence-source"), evidenceSource,
         QStringLiteral("--evidence"), evidence,
         QStringLiteral("--step-id"), stepId,
         QStringLiteral("--step-description"), stepDescription,
         QStringLiteral("--requires-approval"), QStringLiteral("1"),
         QStringLiteral("--control-socket"), controlSocket_});
}

bool DevAgentControlClient::startOperation(QString operation, QStringList arguments) {
    if (!configured() || active_ || process_.state() != QProcess::NotRunning) {
        emit operationFinished(operation, false,
            configured() ? QStringLiteral("DevAgent client is busy")
                         : QStringLiteral("DevAgent executable or control socket is not configured"));
        return false;
    }
    activeOperation_ = std::move(operation);
    standardOutput_.clear();
    standardError_.clear();
    active_ = true;
    emit busyChanged();
    process_.setProgram(executable_);
    process_.setArguments(std::move(arguments));
    process_.setProcessChannelMode(QProcess::SeparateChannels);
    process_.start(QIODevice::ReadOnly);
    timeout_.start();
    return true;
}

void DevAgentControlClient::collectOutput() {
    standardOutput_ += process_.readAllStandardOutput();
    standardError_ += process_.readAllStandardError();
    if (standardOutput_.size() + standardError_.size() > kMaxOutputBytes) {
        timeout_.stop();
        process_.kill();
        const bool submitMayHaveBeenAccepted =
            activeOperation_ == QStringLiteral("goal-submit");
        finishOperation(false, submitMayHaveBeenAccepted
            ? QStringLiteral("INDETERMINATE: DevAgent output exceeded 64 KiB after goal submission started; the server may have persisted the goal. Do not retry automatically; query goals and reconcile manually.")
            : QStringLiteral("DevAgent response exceeded the 64 KiB limit"));
    }
}

void DevAgentControlClient::processFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    if (!active_) return;
    collectOutput();
    timeout_.stop();
    QString output = QString::fromUtf8(standardOutput_).trimmed();
    const QString error = QString::fromUtf8(standardError_).trimmed();
    if (!error.isEmpty()) output += (output.isEmpty() ? QString{} : QStringLiteral("\n")) + error;
    const bool success = exitStatus == QProcess::NormalExit && exitCode == 0;
    if (output.isEmpty()) output = success ? QStringLiteral("DevAgent request completed")
                                           : QStringLiteral("DevAgent request failed without diagnostic output");
    finishOperation(success, std::move(output));
}

void DevAgentControlClient::processError(QProcess::ProcessError error) {
    if (!active_ || error != QProcess::FailedToStart) return;
    timeout_.stop();
    finishOperation(false, QStringLiteral("Cannot start configured DevAgent executable: ") +
        process_.errorString());
}

void DevAgentControlClient::handleTimeout() {
    if (!active_) return;
    const bool submitMayHaveBeenAccepted =
        activeOperation_ == QStringLiteral("goal-submit");
    process_.kill();
    finishOperation(false, submitMayHaveBeenAccepted
        ? QStringLiteral("INDETERMINATE: goal submission timed out after dispatch began; the DevAgent server may have persisted it. Do not retry automatically; query goals and reconcile manually.")
        : QStringLiteral("DevAgent operation timed out after 10 seconds"));
}

void DevAgentControlClient::finishOperation(bool success, QString output) {
    if (!active_) return;
    active_ = false;
    timeout_.stop();
    const QString operation = std::exchange(activeOperation_, {});
    emit busyChanged();
    emit operationFinished(operation, success, std::move(output));
}

#include "runtime/hardware_sensor_worker.hpp"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

#include <algorithm>
#include <cmath>
#include <utility>

namespace automind::runtime {
namespace {
constexpr qsizetype kMaxLineBytes = 1024 * 1024;
constexpr int kMaxSnapshotAgeMs = 30'000;
constexpr int kMaxFutureSkewMs = 30'000;
constexpr int kMaxRestartDelayMs = 30'000;
}

HardwareSensorWorker::HardwareSensorWorker(QObject* parent)
    : QObject(parent) {
    process_.setProcessChannelMode(QProcess::SeparateChannels);
    restartTimer_.setSingleShot(true);

    connect(&process_, &QProcess::readyReadStandardOutput,
            this, &HardwareSensorWorker::readStandardOutput);
    connect(&process_, &QProcess::readyReadStandardError,
            this, &HardwareSensorWorker::readStandardError);
    connect(&process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, &HardwareSensorWorker::handleFinished);
    connect(&process_, &QProcess::errorOccurred,
            this, &HardwareSensorWorker::handleProcessError);
    connect(&restartTimer_, &QTimer::timeout,
            this, &HardwareSensorWorker::launch);
}

HardwareSensorWorker::~HardwareSensorWorker() {
    stop();
}

void HardwareSensorWorker::configure(QString executable, QStringList arguments) {
    if (process_.state() != QProcess::NotRunning) {
        emit diagnostic(QStringLiteral("Cannot reconfigure hardware worker while it is running."));
        return;
    }
    executable_ = std::move(executable);
    arguments_ = std::move(arguments);
}

void HardwareSensorWorker::start() {
    explicitlyStopped_ = false;
    restartDelayMs_ = 1000;
    restartTimer_.stop();
    launch();
}

void HardwareSensorWorker::stop() {
    explicitlyStopped_ = true;
    restartTimer_.stop();
    stdoutBuffer_.clear();

    if (process_.state() == QProcess::NotRunning) {
        setState(QStringLiteral("stopped"));
        return;
    }

    process_.terminate();
    if (!process_.waitForFinished(1500)) {
        process_.kill();
        process_.waitForFinished(1500);
    }
    setState(QStringLiteral("stopped"));
}

bool HardwareSensorWorker::isRunning() const noexcept {
    return process_.state() == QProcess::Running;
}

bool HardwareSensorWorker::parseSnapshotLine(
    const QByteArray& line,
    QJsonObject* snapshot,
    QString* error) {
    const auto fail = [error](const QString& message) {
        if (error != nullptr)
            *error = message;
        return false;
    };

    if (snapshot == nullptr)
        return fail(QStringLiteral("Snapshot output pointer is null."));
    if (line.isEmpty() || line.size() > kMaxLineBytes)
        return fail(QStringLiteral("Snapshot line is empty or exceeds the size limit."));

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(line, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return fail(QStringLiteral("Snapshot is not a valid JSON object."));

    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("schemaVersion")).toInt(-1) != 1)
        return fail(QStringLiteral("Unsupported hardware snapshot schema version."));
    if (!object.value(QStringLiteral("timestampUtc")).isString())
        return fail(QStringLiteral("Snapshot timestampUtc is missing or invalid."));
    if (!object.value(QStringLiteral("sensors")).isArray())
        return fail(QStringLiteral("Snapshot sensors field is missing or invalid."));

    const QDateTime timestamp = QDateTime::fromString(
        object.value(QStringLiteral("timestampUtc")).toString(), Qt::ISODateWithMs);
    if (!timestamp.isValid() || timestamp.timeSpec() == Qt::LocalTime)
        return fail(QStringLiteral("Snapshot timestamp must be a valid UTC/offset ISO-8601 value."));

    const qint64 ageMs = timestamp.msecsTo(QDateTime::currentDateTimeUtc());
    if (ageMs > kMaxSnapshotAgeMs || ageMs < -kMaxFutureSkewMs)
        return fail(QStringLiteral("Snapshot timestamp is stale or too far in the future."));

    const QJsonArray sensors = object.value(QStringLiteral("sensors")).toArray();
    for (const QJsonValue& value : sensors) {
        if (!value.isObject())
            return fail(QStringLiteral("Snapshot contains a non-object sensor entry."));
        const QJsonObject sensor = value.toObject();
        if (!sensor.value(QStringLiteral("sensorType")).isString() ||
            !sensor.value(QStringLiteral("hardwareType")).isString() ||
            !sensor.value(QStringLiteral("sensorName")).isString() ||
            !sensor.value(QStringLiteral("value")).isDouble()) {
            return fail(QStringLiteral("Snapshot contains a sensor entry with invalid fields."));
        }
        const double reading = sensor.value(QStringLiteral("value")).toDouble();
        if (!std::isfinite(reading))
            return fail(QStringLiteral("Snapshot contains a non-finite sensor value."));
    }

    *snapshot = object;
    if (error != nullptr)
        error->clear();
    return true;
}

void HardwareSensorWorker::launch() {
    if (explicitlyStopped_)
        return;
    if (executable_.isEmpty()) {
        setState(QStringLiteral("unconfigured"));
        emit diagnostic(QStringLiteral("Hardware sensor worker executable is not configured."));
        return;
    }
    if (process_.state() != QProcess::NotRunning)
        return;

    stdoutBuffer_.clear();
    process_.setProgram(executable_);
    process_.setArguments(arguments_);
    process_.start();
    setState(QStringLiteral("starting"));
}

void HardwareSensorWorker::readStandardOutput() {
    stdoutBuffer_.append(process_.readAllStandardOutput());
    if (stdoutBuffer_.size() > kMaxLineBytes && !stdoutBuffer_.contains('\n')) {
        stdoutBuffer_.clear();
        emit diagnostic(QStringLiteral("Discarded oversized unterminated hardware worker output."));
        return;
    }
    processCompleteLines();
}

void HardwareSensorWorker::processCompleteLines() {
    while (true) {
        const qsizetype newline = stdoutBuffer_.indexOf('\n');
        if (newline < 0)
            break;

        const QByteArray line = stdoutBuffer_.left(newline).trimmed();
        stdoutBuffer_.remove(0, newline + 1);
        if (line.isEmpty())
            continue;

        QJsonObject snapshot;
        QString error;
        if (!parseSnapshotLine(line, &snapshot, &error)) {
            emit diagnostic(QStringLiteral("Rejected hardware snapshot: %1").arg(error));
            continue;
        }

        restartDelayMs_ = 1000;
        setState(snapshot.value(QStringLiteral("status")).toString(QStringLiteral("connected")));
        emit snapshotReceived(snapshot);
    }

    if (stdoutBuffer_.size() > kMaxLineBytes) {
        stdoutBuffer_.clear();
        emit diagnostic(QStringLiteral("Discarded oversized hardware worker output buffer."));
    }
}

void HardwareSensorWorker::readStandardError() {
    const QByteArray bytes = process_.readAllStandardError();
    if (!bytes.isEmpty())
        emit diagnostic(QString::fromLocal8Bit(bytes).trimmed().left(4096));
}

void HardwareSensorWorker::handleFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    stdoutBuffer_.clear();
    if (explicitlyStopped_) {
        setState(QStringLiteral("stopped"));
        return;
    }

    emit diagnostic(QStringLiteral("Hardware sensor worker exited (code %1, status %2).")
        .arg(exitCode)
        .arg(exitStatus == QProcess::NormalExit ? QStringLiteral("normal")
                                                : QStringLiteral("crash")));
    setState(QStringLiteral("disconnected"));
    scheduleRestart();
}

void HardwareSensorWorker::handleProcessError(QProcess::ProcessError error) {
    emit diagnostic(QStringLiteral("Hardware sensor worker process error: %1")
        .arg(static_cast<int>(error)));
    if (!explicitlyStopped_ && process_.state() == QProcess::NotRunning)
        scheduleRestart();
}

void HardwareSensorWorker::scheduleRestart() {
    if (explicitlyStopped_ || restartTimer_.isActive())
        return;

    setState(QStringLiteral("restarting"));
    restartTimer_.start(restartDelayMs_);
    restartDelayMs_ = std::min(restartDelayMs_ * 2, kMaxRestartDelayMs);
}

void HardwareSensorWorker::setState(const QString& state) {
    emit stateChanged(state);
}

} // namespace automind::runtime

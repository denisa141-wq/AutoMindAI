#pragma once

#include <QByteArray>
#include <QObject>
#include <QJsonObject>
#include <QProcess>
#include <QStringList>
#include <QTimer>

namespace automind::runtime {

// Supervises the optional LibreHardwareMonitor .NET worker. The process is
// launched directly (never through a shell) and communicates over stdout NDJSON.
class HardwareSensorWorker final : public QObject {
    Q_OBJECT

public:
    explicit HardwareSensorWorker(QObject* parent = nullptr);
    ~HardwareSensorWorker() override;

    void configure(QString executable, QStringList arguments = {});
    void start();
    void stop();

    [[nodiscard]] bool isRunning() const noexcept;

    // Shared by the process reader and unit tests. Only schema version 1
    // snapshots with a valid UTC timestamp and sensor array are accepted.
    [[nodiscard]] static bool parseSnapshotLine(
        const QByteArray& line,
        QJsonObject* snapshot,
        QString* error = nullptr);

signals:
    void snapshotReceived(const QJsonObject& snapshot);
    void stateChanged(const QString& state);
    void diagnostic(const QString& message);

private slots:
    void readStandardOutput();
    void readStandardError();
    void handleFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void handleProcessError(QProcess::ProcessError error);
    void scheduleRestart();

private:
    void launch();
    void processCompleteLines();
    void setState(const QString& state);

    QProcess process_;
    QTimer restartTimer_;
    QByteArray stdoutBuffer_;
    QString executable_;
    QStringList arguments_;
    int restartDelayMs_{1000};
    bool explicitlyStopped_{true};
};

} // namespace automind::runtime

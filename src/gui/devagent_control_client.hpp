#pragma once

#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTimer>

class DevAgentControlClient final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool configured READ configured CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit DevAgentControlClient(QString executable, QString controlSocket,
                                   QObject* parent = nullptr);

    [[nodiscard]] bool configured() const noexcept;
    [[nodiscard]] bool busy() const noexcept;

    Q_INVOKABLE bool requestStatus();
    Q_INVOKABLE bool requestGoals();
    Q_INVOKABLE bool authorizeStep(const QString& goalId, const QString& stepId);
    // Remote proposals are deliberately submitted with owner approval required.
    Q_INVOKABLE bool submitEngineeringGoal(
        const QString& goalId, const QString& title, int priority,
        const QString& evidenceSource, const QString& evidence,
        const QString& stepId, const QString& stepDescription);

signals:
    void busyChanged();
    void operationFinished(const QString& operation, bool success,
                           const QString& output);

private slots:
    void collectOutput();
    void processFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void processError(QProcess::ProcessError error);
    void handleTimeout();

private:
    [[nodiscard]] bool startOperation(QString operation, QStringList arguments);
    [[nodiscard]] static bool validIdentifier(const QString& value);
    [[nodiscard]] static bool validText(const QString& value, qsizetype maxUtf8Bytes);
    void finishOperation(bool success, QString output);

    QString executable_;
    QString controlSocket_;
    QString activeOperation_;
    QProcess process_;
    QTimer timeout_;
    QByteArray standardOutput_;
    QByteArray standardError_;
    bool active_{false};
};

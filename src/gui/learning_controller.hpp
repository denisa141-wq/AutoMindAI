#pragma once

#include "learning/learning_control.hpp"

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

signals:
    void stateChanged();
    void approvalsChanged();

private:
    void persistEnabled();
    void persistApprovals();
    QString settingsPath_;
    bool enabled_{false};
    automind::learning::CreatorApprovalQueue approvals_;
};

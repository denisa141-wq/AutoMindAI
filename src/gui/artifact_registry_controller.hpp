#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QTimer>

class ArtifactRegistryController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList artifacts READ artifacts NOTIFY artifactsChanged)
    Q_PROPERTY(QVariantList currentArtifacts READ currentArtifacts NOTIFY artifactsChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString registryDirectory READ registryDirectory NOTIFY registryDirectoryChanged)
    Q_PROPERTY(int artifactCount READ artifactCount NOTIFY artifactsChanged)

public:
    explicit ArtifactRegistryController(const QString& configPath, QObject* parent = nullptr);

    QVariantList artifacts() const;
    QVariantList currentArtifacts() const;
    QString status() const;
    QString registryDirectory() const;
    int artifactCount() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool setRegistryDirectory(const QString& directory);
    Q_INVOKABLE bool openArtifactLocation(const QString& artifactId) const;

signals:
    void artifactsChanged();
    void statusChanged();
    void registryDirectoryChanged();

private:
    void loadRegistry();
    void setStatus(QString status);
    void saveRegistryDirectory() const;
    QString defaultRegistryDirectory() const;

    QString configPath_;
    QString settingsPath_;
    QString registryDirectory_;
    QVariantList artifacts_;
    QString status_;
    QTimer refreshTimer_;
};

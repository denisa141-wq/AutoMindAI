#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

class FolderDialogAdapter : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QUrl selectedFolder READ selectedFolder NOTIFY selectedFolderChanged)

public:
    explicit FolderDialogAdapter(QObject* parent = nullptr);

    [[nodiscard]] QString title() const;
    void setTitle(const QString& title);

    [[nodiscard]] QUrl selectedFolder() const;

    Q_INVOKABLE void open();

signals:
    void titleChanged();
    void selectedFolderChanged();
    void accepted();
    void rejected();

protected:
    // Virtual so the selection/result handling can be tested without opening
    // a native platform dialog in headless CI.
    [[nodiscard]] virtual QUrl chooseDirectory(
        const QString& title,
        const QUrl& initialDirectory);

private:
    QString title_;
    QUrl selectedFolder_;
};

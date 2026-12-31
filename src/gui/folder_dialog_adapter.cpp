#include "folder_dialog_adapter.hpp"

#include <QFileDialog>

FolderDialogAdapter::FolderDialogAdapter(QObject* parent)
    : QObject(parent) {
}

QString FolderDialogAdapter::title() const {
    return title_;
}

void FolderDialogAdapter::setTitle(const QString& title) {
    if (title_ == title) {
        return;
    }

    title_ = title;
    emit titleChanged();
}

QUrl FolderDialogAdapter::selectedFolder() const {
    return selectedFolder_;
}

void FolderDialogAdapter::open() {
    const QUrl selection = chooseDirectory(title_, selectedFolder_);
    if (!selection.isValid() || selection.isEmpty() || !selection.isLocalFile()) {
        emit rejected();
        return;
    }

    if (selectedFolder_ != selection) {
        selectedFolder_ = selection;
        emit selectedFolderChanged();
    }
    emit accepted();
}

QUrl FolderDialogAdapter::chooseDirectory(
    const QString& title,
    const QUrl& initialDirectory) {
    return QFileDialog::getExistingDirectoryUrl(
        nullptr,
        title,
        initialDirectory,
        QFileDialog::ShowDirsOnly);
}

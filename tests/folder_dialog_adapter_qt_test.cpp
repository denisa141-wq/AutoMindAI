#include "folder_dialog_adapter.hpp"

#include <QApplication>
#include <QDialogButtonBox>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QMetaProperty>
#include <QUrl>

#include <iostream>

namespace {
int failures = 0;

void check(bool condition, const char* expression, int line) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL line " << line << ": " << expression << '\n';
    }
}

#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __LINE__)

class StubFolderDialog final : public FolderDialogAdapter {
public:
    using FolderDialogAdapter::FolderDialogAdapter;

    QUrl nextSelection;
    QString observedTitle;
    QUrl observedInitialDirectory;

protected:
    QUrl chooseDirectory(const QString& title, const QUrl& initialDirectory) override {
        observedTitle = title;
        observedInitialDirectory = initialDirectory;
        return nextSelection;
    }
};

void folder_dialog_adapter_accepts_only_local_directory_selections() {
    StubFolderDialog dialog;
    const QString title = QStringLiteral("Select a folder");
    const QUrl chosen = QUrl::fromLocalFile(QStringLiteral("/tmp/automindai-folder-test"));

    int accepted = 0;
    int rejected = 0;
    int titleChanged = 0;
    int folderChanged = 0;
    QObject::connect(&dialog, &FolderDialogAdapter::accepted, [&accepted]() { ++accepted; });
    QObject::connect(&dialog, &FolderDialogAdapter::rejected, [&rejected]() { ++rejected; });
    QObject::connect(&dialog, &FolderDialogAdapter::titleChanged, [&titleChanged]() { ++titleChanged; });
    QObject::connect(&dialog, &FolderDialogAdapter::selectedFolderChanged,
                     [&folderChanged]() { ++folderChanged; });

    dialog.setTitle(title);
    CHECK(dialog.title() == title);
    CHECK(titleChanged == 1);

    dialog.nextSelection = chosen;
    dialog.open();
    CHECK(dialog.observedTitle == title);
    CHECK(dialog.observedInitialDirectory.isEmpty());
    CHECK(dialog.selectedFolder() == chosen);
    CHECK(accepted == 1);
    CHECK(rejected == 0);
    CHECK(folderChanged == 1);

    // Re-selecting the same folder remains accepted without a redundant
    // selectedFolderChanged notification.
    dialog.open();
    CHECK(accepted == 2);
    CHECK(folderChanged == 1);

    // Cancellation and non-local URLs must never be reported as accepted.
    dialog.nextSelection = QUrl();
    dialog.open();
    CHECK(accepted == 2);
    CHECK(rejected == 1);
    CHECK(dialog.selectedFolder() == chosen);

    dialog.nextSelection = QUrl(QStringLiteral("https://example.invalid/folder"));
    dialog.open();
    CHECK(accepted == 2);
    CHECK(rejected == 2);
    CHECK(dialog.selectedFolder() == chosen);
}

void qml_dialog_types_are_available_without_qtquick_dialogs_folder_or_message_types() {
    StubFolderDialog folderDialog;
    folderDialog.setTitle(QStringLiteral("Choose an AutoMindAI folder"));
    folderDialog.nextSelection = QUrl::fromLocalFile(QStringLiteral("/tmp/automindai-qml-context"));
    int accepted = 0;
    QObject::connect(&folderDialog, &FolderDialogAdapter::accepted, [&accepted]() { ++accepted; });

    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("folderDialog"), &folderDialog);
    QQmlComponent component(&engine);
    component.setData(R"QML(
        import QtQuick
        import QtQuick.Controls

        Item {
            function openFolderDialog() {
                folderDialog.open()
            }

            Dialog {
                objectName: "restoreConfirmDialog"
                modal: true
                standardButtons: DialogButtonBox.Yes | DialogButtonBox.No
                contentItem: Label {
                    text: "Restore this backup?"
                    wrapMode: Text.WordWrap
                }
            }
        }
    )QML", QUrl());

    QObject* root = component.create();
    if (!root) {
        const auto errors = component.errors();
        for (const auto& error : errors) {
            std::cerr << error.toString().toStdString() << '\n';
        }
    }
    CHECK(root != nullptr);
    if (!root) {
        return;
    }

    QObject* restoreDialog = root->findChild<QObject*>(QStringLiteral("restoreConfirmDialog"));
    CHECK(restoreDialog != nullptr);
    CHECK(folderDialog.title() == QStringLiteral("Choose an AutoMindAI folder"));
    CHECK(folderDialog.metaObject()->indexOfMethod("open()") >= 0);
    CHECK(folderDialog.selectedFolder().isEmpty());

    const bool invoked = QMetaObject::invokeMethod(root, "openFolderDialog");
    CHECK(invoked);
    CHECK(accepted == 1);
    CHECK(folderDialog.selectedFolder() ==
          QUrl::fromLocalFile(QStringLiteral("/tmp/automindai-qml-context")));

    if (restoreDialog) {
        const int expectedButtons = static_cast<int>(
            QDialogButtonBox::Yes | QDialogButtonBox::No);
        CHECK(restoreDialog->property("standardButtons").toInt() == expectedButtons);
    }

    delete root;
}
}

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    qml_dialog_types_are_available_without_qtquick_dialogs_folder_or_message_types();
    folder_dialog_adapter_accepts_only_local_directory_selections();

    if (failures != 0) {
        std::cerr << failures << " folder dialog compatibility checks failed\n";
        return 1;
    }

    std::cout << "All Qt 6.2 dialog compatibility checks passed\n";
    return 0;
}

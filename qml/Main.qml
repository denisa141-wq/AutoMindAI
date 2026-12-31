import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window

ApplicationWindow {
    FileDialog {
        id: avatarModelDialog
        title: "Выберите 3D-модель ассистента"
        fileMode: FileDialog.OpenFile
        nameFilters: ["3D-модели glTF (*.glb *.gltf)"]
        onAccepted: profileController.importAvatarModel(selectedFile)
    }


    FileDialog {
        id: backupFilesDialog
        title: "Выберите файлы для резервирования внутри исходной папки"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["Все файлы (*)"]
        onAccepted: backupController.addFiles(selectedFiles)
    }
    FolderDialog {
        id: backupSourceFolderDialog
        title: "Выберите исходную папку данных"
        onAccepted: backupController.setSourceRoot(selectedFolder.toLocalFile())
    }
    FolderDialog {
        id: backupDestinationFolderDialog
        title: "Выберите папку для резервных копий"
        onAccepted: backupController.setBackupRoot(selectedFolder.toLocalFile())
    }
    FolderDialog {
        id: artifactRegistryFolderDialog
        title: "Выберите общую папку реестра установочных пакетов"
        onAccepted: artifactRegistryController.setRegistryDirectory(selectedFolder.toLocalFile())
    }
    FileDialog {
        id: trainingDatasetDialog
        title: "Выберите проверенный синтетический JSONL-набор"
        fileMode: FileDialog.OpenFile
        nameFilters: ["JSON Lines (*.jsonl)"]
        onAccepted: trainingDatasetPath.text = selectedFile.toLocalFile()
    }
    MessageDialog {
        id: restoreConfirmDialog
        property string snapshotId: ""
        title: "Подтверждение восстановления"
        text: "Файлы из выбранной резервной копии заменят текущие файлы. Продолжить?"
        buttons: MessageDialog.Yes | MessageDialog.No
        onAccepted: backupController.restoreSnapshot(snapshotId, true)
    }

    id: window
    width: 1440
    height: 900
    minimumWidth: 1040
    minimumHeight: 720
    readonly property bool compactLayout: width < 1280
    readonly property bool assistantPresentationActive: chatController.busy ||
        (voiceController !== null && voiceController.speaking)
    visible: true
    title: "AutoMindAI"
    color: AutoMindTheme.background

    onClosing: function(close) {
        if (trayController.available) {
            close.accepted = false
            trayController.hideToTray()
        }
    }

    property bool editingProfile: profileController.firstRun
    property string page: "dashboard"
    property bool agentPanelExpanded: true
    property bool agentPanelVisible: true
    property string trainingStatusText: "Шлюз обучения не запущен. Укажите адрес локального Training Gateway."
    property string trainingJobId: ""
    property int trainingProgressValue: 0
    property string profileSaveStatusText: ""
    property bool showArtifactHistory: false

    onPageChanged: {
        if (page === "builds") artifactRegistryController.refresh()
    }

    Connections {
        target: profileController
        function onProfileChanged() {
            window.profileSaveStatusText = "Есть изменения профиля, не сохранённые на диск."
        }
        function onSaved() {
            window.profileSaveStatusText = "Профиль ассистента сохранён."
        }
        function onErrorChanged() {
            if (profileController.lastError.length > 0)
                window.profileSaveStatusText = profileController.lastError
        }
    }

    Connections {
        target: learningController
        function onTrainingJobQueued(id) {
            window.trainingJobId = id
            window.trainingProgressValue = 0
            window.trainingStatusText = "Задание поставлено в очередь: " + id
        }
        function onTrainingJobProgress(id, status, progress) {
            window.trainingJobId = id
            window.trainingProgressValue = progress
            window.trainingStatusText = "Задание " + id + ": " + status + " (" + progress + "%)"
        }
        function onTrainingJobFinished(id, version) {
            window.trainingProgressValue = 100
            window.trainingStatusText = "Кандидат модели зарегистрирован: " + version + ". Production не изменён."
        }
        function onTrainingJobFailed(id, error) {
            window.trainingStatusText = "Ошибка обучения: " + error
        }
    }

    Component.onCompleted: {
        if (profileController.firstRun) page = "assistant"
    }

    palette.window: AutoMindTheme.background
    palette.windowText: AutoMindTheme.textPrimary
    palette.base: AutoMindTheme.surface
    palette.text: AutoMindTheme.textPrimary
    palette.button: AutoMindTheme.surfaceElevated
    palette.buttonText: AutoMindTheme.textPrimary
    palette.highlight: AutoMindTheme.accent

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: AutoMindTheme.background }
            GradientStop { position: 0.58; color: AutoMindTheme.background }
            GradientStop { position: 1.0; color: AutoMindTheme.surface }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.preferredWidth: window.compactLayout ? 216 : AutoMindTheme.sidebarWidth
            Layout.fillHeight: true
            color: "#111a26"
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: window.compactLayout ? 14 : 18
                spacing: window.compactLayout ? 10 : 14
                RowLayout {
                    spacing: 10
                    Rectangle { width: 38; height: 38; radius: 11; color: "#174b57"; border.color: AutoMindTheme.accentBright; border.width: 1
                        Text { anchors.centerIn: parent; text: "A"; font.pixelSize: 22; font.bold: true; color: "white" }
                    }
                    Column {
                        Text { text: "AutoMindAI"; color: "#f4f7fb"; font.pixelSize: 17; font.bold: true }
                        Text { text: "AUTOMOTIVE INTELLIGENCE"; color: "#77879a"; font.pixelSize: 8; font.letterSpacing: 1.2 }
                    }
                }
                Rectangle { Layout.fillWidth: true; height: 1; color: "#26384b" }
                Text { text: "РАБОЧЕЕ ПРОСТРАНСТВО"; color: "#718096"; font.pixelSize: 9; font.bold: true; font.letterSpacing: 1.1 }
                NavButton { label: "Обзор"; symbol: "▦"; selected: page === "dashboard"; onClicked: page = "dashboard" }
                NavButton { label: "Диагностика"; symbol: "⌁"; selected: page === "diagnostics"; onClicked: page = "diagnostics" }
                NavButton { label: "ECU / Прошивки"; symbol: "▤"; selected: page === "ecu"; onClicked: page = "ecu" }
                NavButton { label: "База знаний"; symbol: "▧"; selected: page === "knowledge"; onClicked: page = "knowledge" }
                NavButton { label: "Обучение ИИ"; symbol: "▣"; selected: page === "learning"; onClicked: page = "learning" }
                NavButton { label: "Резервные копии"; symbol: "▣"; selected: page === "backup"; onClicked: page = "backup" }
                NavButton { label: "Приложения и сборки"; symbol: "▣"; selected: page === "builds"; onClicked: page = "builds" }
                Item { Layout.fillHeight: true }
                Rectangle { Layout.fillWidth: true; height: 1; color: "#26384b" }
                NavButton { label: "AI-ассистент"; symbol: "◉"; selected: page === "assistant"; onClicked: { page = "assistant"; editingProfile = false } }
                NavButton { label: "AI чат"; symbol: "✉"; selected: page === "chat"; onClicked: page = "chat" }
                NavButton { label: "Память ассистента"; symbol: "▣"; selected: page === "memory"; onClicked: page = "memory" }
                NavButton { label: "Настройки"; symbol: "⚙"; selected: page === "settings"; onClicked: page = "settings" }
                Text { text: "ЛОКАЛЬНОЕ РАБОЧЕЕ МЕСТО"; color: "#65758a"; font.pixelSize: 9 }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: window.compactLayout ? 14 : 22
                spacing: window.compactLayout ? 12 : 16

                RowLayout {
                    Layout.fillWidth: true
                    ColumnLayout {
                        spacing: 3
                        Text { text: page === "assistant" ? (profileController.firstRun ? "Настройка ассистента" : "Ваш ассистент") : pageTitle(); color: "#f2f5f9"; font.pixelSize: window.compactLayout ? 22 : 27; font.bold: true }
                        Text { text: page === "assistant" ? "Внешность, язык и стиль общения можно изменить позже" : "Единая среда автомобильной диагностики"; color: "#8795a7"; font.pixelSize: 12 }
                    }
                    Item { Layout.fillWidth: true }
                    Rectangle { radius: 9; color: "#142b2e"; border.color: "#28585b"; width: 112; height: 32; visible: !window.compactLayout
                        Text { anchors.centerIn: parent; text: "AUTOMINDAI"; color: "#c2cad5"; font.pixelSize: 8; font.bold: true }
                    }
                    Rectangle {
                        radius: 9; color: chatController.configured ? "#102d2b" : "#30251b"
                        border.color: chatController.configured ? "#286a61" : "#76552d"
                        width: 108; height: 32
                        RowLayout { anchors.centerIn: parent; spacing: 7
                            Rectangle { width: 7; height: 7; radius: 4; color: chatController.configured ? AutoMindTheme.success : AutoMindTheme.warning }
                            Text { text: "Локальный ИИ"; color: "#d8e3ef"; font.pixelSize: 9 }
                        }
                    }
                    Rectangle {
                        visible: !window.compactLayout
                        radius: 9; color: chatController.cloudFallbackAvailable ? "#102d2b" : "#172333"
                        border.color: chatController.cloudFallbackAvailable ? "#286a61" : "#2a4055"
                        width: 88; height: 32
                        RowLayout { anchors.centerIn: parent; spacing: 7
                            Rectangle { width: 7; height: 7; radius: 4; color: chatController.cloudFallbackAvailable ? AutoMindTheme.success : "#71849d" }
                            Text { text: "Облако"; color: "#d8e3ef"; font.pixelSize: 9 }
                        }
                    }
                    Button {
                        text: window.compactLayout ? "В трей" : "В системный трей"
                        enabled: trayController.available
                        onClicked: trayController.hideToTray()
                        implicitWidth: window.compactLayout ? 68 : 88
                        ToolTip.visible: hovered
                        ToolTip.text: "Скрыть окно AutoMindAI, оставив программу работающей"
                    }
                    Button {
                        text: window.compactLayout
                            ? (!agentPanelVisible ? "Статус" : agentPanelExpanded ? "Свернуть" : "Статус")
                            : (!agentPanelVisible ? "Статус системы" : agentPanelExpanded ? "Свернуть статус" : "Развернуть статус")
                        onClicked: {
                            if (!agentPanelVisible) {
                                agentPanelVisible = true
                                agentPanelExpanded = true
                            } else {
                                agentPanelExpanded = !agentPanelExpanded
                            }
                        }
                        highlighted: agentPanelVisible && agentPanelExpanded
                        implicitWidth: window.compactLayout ? 78 : 96
                    }
                }

                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: page === "assistant" ? 0 : page === "dashboard" ? 1 : 2

                    // Assistant profile / first-run setup
                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: width
                        contentHeight: assistantColumn.implicitHeight
                        ColumnLayout {
                            id: assistantColumn
                            width: parent.width
                            spacing: 18
                            Rectangle {
                                Layout.fillWidth: true
                            Layout.preferredHeight: 350
                                radius: 16
                                color: "#162333"
                                border.color: "#2a4055"
                                ColumnLayout {
                                    anchors.fill: parent; anchors.margins: 22; spacing: 16
                                    RowLayout {
                                        Layout.fillWidth: true
                                        ColumnLayout {
                                            spacing: 4
                                            Text { text: "1. Выберите внешний вид"; color: "#f1f5fa"; font.pixelSize: 17; font.bold: true }
                                            Text { text: "Режим отображения, 2D-портрет и 3D-модель настраиваются независимо от голоса и памяти ассистента."; color: "#91a0b2"; font.pixelSize: 11; wrapMode: Text.WordWrap }
                                        }
                                        Item { Layout.fillWidth: true }
                                        ComboBox { model: ["Реалистичный 3D", "Стилизованный 3D", "2D-портрет", "Минималистичный"]; currentIndex: styleIndex(); onActivated: profileController.avatarStyle = ["realistic-3d", "stylized-3d", "2d", "minimal"][currentIndex] }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text { text: "Вариант 2D-портрета"; color: "#91a0b2"; font.pixelSize: 11 }
                                        Item { Layout.fillWidth: true }
                                        ComboBox {
                                            model: ["Классический · светлый", "Технологичный · серебристый"]
                                            currentIndex: profileController.avatarPortrait === "cyber" ? 1 : 0
                                            ToolTip.text: "Показывается в режимах 2D-портрет и Минималистичный."
                                            ToolTip.visible: hovered
                                            onActivated: profileController.avatarPortrait = currentIndex === 1 ? "cyber" : "classic"
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 14
                                        AvatarChoice { Layout.fillWidth: true; gender: "female"; label: "Женский"; selected: profileController.avatarGender === "female"; onClicked: { profileController.avatarGender = "female"; profileController.voiceId = "ru-RU-female-1" } }
                                        AvatarChoice { Layout.fillWidth: true; gender: "male"; label: "Мужской"; selected: profileController.avatarGender === "male"; onClicked: { profileController.avatarGender = "male"; profileController.voiceId = "ru-RU-male-1" } }
                                        AvatarChoice { Layout.fillWidth: true; gender: "neutral"; label: "Нейтральный"; selected: profileController.avatarGender === "neutral"; onClicked: profileController.avatarGender = "neutral" }
                                    }
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 112
                                radius: 16
                                color: "#162333"
                                border.color: "#2a4055"
                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 22
                                    spacing: 8
                                    Text { text: "Файл 3D-модели (необязательно)"; color: "#f1f5fa"; font.pixelSize: 16; font.bold: true }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        TextField {
                                            Layout.fillWidth: true
                                            readOnly: true
                                            text: profileController.avatarModelUrl.toString()
                                            placeholderText: "Файл модели не выбран"
                                        }
                                        Button {
                                            text: "Выбрать файл"
                                            onClicked: avatarModelDialog.open()
                                        }
                                        Button {
                                            text: "Сбросить"
                                            enabled: profileController.avatarModelUrl.toString().length > 0
                                            onClicked: profileController.avatarModelUrl = ""
                                        }
                                    }
                                    Text { text: "Выберите доверенную локальную модель GLB/GLTF. Без модели останется встроенный макет."; color: "#91a0b2"; font.pixelSize: 10; wrapMode: Text.WordWrap }
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true; Layout.preferredHeight: 330; radius: 16; color: "#162333"; border.color: "#2a4055"
                                GridLayout {
                                    anchors.fill: parent; anchors.margins: 22; columns: 2; columnSpacing: 22; rowSpacing: 16
                                    Text { text: "2. Параметры ассистента"; color: "#f1f5fa"; font.pixelSize: 17; font.bold: true; Layout.columnSpan: 2 }
                                    FieldLabel { text: "Имя ассистента" }
                                    TextField { Layout.fillWidth: true; text: profileController.assistantName; onTextEdited: profileController.assistantName = text; placeholderText: "AutoMind" }
                                    FieldLabel { text: "Язык интерфейса и речи" }
                                    ComboBox { Layout.fillWidth: true; model: ["Русский", "English", "Latviešu", "Deutsch"]; currentIndex: languageIndex(); onActivated: profileController.language = ["ru-RU", "en-US", "lv-LV", "de-DE"][currentIndex] }
                                    FieldLabel { text: "Манера общения" }
                                    ComboBox { Layout.fillWidth: true; model: ["Техническая", "Краткая", "Подробная", "Дружелюбная"]; currentIndex: communicationIndex(); onActivated: profileController.communicationStyle = ["technical", "concise", "detailed", "friendly"][currentIndex] }
                                    FieldLabel { text: "Стиль голоса" }
                                    ComboBox { Layout.fillWidth: true; model: ["Спокойный", "Нейтральный", "Технический", "Дружелюбный"]; currentIndex: voiceStyleIndex(); onActivated: profileController.voiceStyle = ["calm", "neutral", "technical", "friendly"][currentIndex] }
                                    FieldLabel { text: "Голосовые ответы (TTS)" }
                                    Switch { checked: profileController.speechEnabled; onToggled: profileController.speechEnabled = checked; text: checked ? "Включён" : "Выключен" }
                                    FieldLabel { text: "Голосовой профиль" }
                                    ComboBox { Layout.fillWidth: true; model: ["Женский · Русский", "Мужской · Русский"]; currentIndex: profileController.voiceId.indexOf("-male-") >= 0 ? 1 : 0; onActivated: profileController.voiceId = currentIndex === 0 ? "ru-RU-female-1" : "ru-RU-male-1" }
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Item { Layout.fillWidth: true }
                                Button { text: "Сохранить настройки"; highlighted: true; onClicked: { if (profileController.saveProfile()) { page = "dashboard"; editingProfile = false } } }
                            }
                            Text { visible: profileController.lastError.length > 0; text: profileController.lastError; color: "#ff8b8b"; wrapMode: Text.WordWrap }
                        }
                    }

                    // Dashboard
                    Flickable {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        contentWidth: width
                        contentHeight: dashColumn.implicitHeight
                        ColumnLayout {
                            id: dashColumn; width: parent.width; spacing: 18
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 470
                                Layout.minimumHeight: 390
                                radius: 18
                                color: "#101d2d"
                                border.color: "#245078"
                                clip: true
                                RowLayout { anchors.fill: parent; anchors.margins: 18; spacing: 18
                                    Item {
                                        Layout.preferredWidth: 310
                                        Layout.minimumWidth: 245
                                        Layout.preferredHeight: 430
                                        Rectangle {
                                            anchors.fill: parent
                                            radius: 16
                                            color: "#081321"
                                            border.color: "#286398"
                                            clip: true
                                            Loader {
                                                id: avatar3dLoader
                                                anchors.fill: parent
                                                active: avatarController.avatarMode === "ThreeDimensional" && (profileController.avatarStyle === "realistic-3d" || profileController.avatarStyle === "stylized-3d" || profileController.avatarModelUrl.toString().length > 0)
                                                source: active ? "Avatar3D.qml" : ""
                                            }
                                            Binding {
                                                target: avatar3dLoader.item
                                                property: "gender"
                                                value: profileController.avatarGender
                                                when: avatar3dLoader.status === Loader.Ready
                                            }
                                            Binding {
                                                target: avatar3dLoader.item
                                                property: "modelSource"
                                                value: profileController.avatarModelUrl
                                                when: avatar3dLoader.status === Loader.Ready
                                            }
                                            Binding { target: avatar3dLoader.item; property: "riggedModelSource"; value: avatarRiggedQmlUrl; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "motionAmount"; value: avatarController.reduceAnimationRate ? 0.35 : 1.0; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "eyeBlinkLeft"; value: avatarController.eyeBlinkLeft; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "eyeBlinkRight"; value: avatarController.eyeBlinkRight; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "pupilDilate"; value: avatarController.pupilDilate; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "gazeYaw"; value: avatarController.gazeYaw; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "gazePitch"; value: avatarController.gazePitch; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "browDownLeft"; value: avatarController.browDownLeft; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "browDownRight"; value: avatarController.browDownRight; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "browInnerUpLeft"; value: avatarController.browInnerUpLeft; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "browInnerUpRight"; value: avatarController.browInnerUpRight; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "mouthSmileLeft"; value: avatarController.mouthSmileLeft; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "mouthSmileRight"; value: avatarController.mouthSmileRight; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "mouthFrownLeft"; value: avatarController.mouthFrownLeft; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "mouthFrownRight"; value: avatarController.mouthFrownRight; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "jawOpen"; value: avatarController.jawOpen; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "mouthPucker"; value: avatarController.mouthPucker; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "cheekPuffLeft"; value: avatarController.cheekPuffLeft; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "cheekPuffRight"; value: avatarController.cheekPuffRight; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "tongueOut"; value: avatarController.tongueOut; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "tongueUp"; value: avatarController.tongueUp; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "tongueDown"; value: avatarController.tongueDown; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "tongueCurl"; value: avatarController.tongueCurl; when: avatar3dLoader.status === Loader.Ready }
                                            Binding {
                                                target: avatar3dLoader.item
                                                property: "activity"
                                                value: avatarController.activity
                                                when: avatar3dLoader.status === Loader.Ready
                                            }
                                            Binding {
                                                target: avatar3dLoader.item
                                                property: "emotion"
                                                value: avatarController.emotion
                                                when: avatar3dLoader.status === Loader.Ready
                                            }
                                            Binding {
                                                target: avatar3dLoader.item
                                                property: "windStrength"
                                                value: avatarController.windStrength
                                                when: avatar3dLoader.status === Loader.Ready
                                            }
                                            Binding {
                                                target: avatar3dLoader.item
                                                property: "lipSyncLevel"
                                                value: avatarController.lipSyncLevel
                                                when: avatar3dLoader.status === Loader.Ready
                                            }
                                            Binding { target: avatar3dLoader.item; property: "joy"; value: avatarController.joy; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "sadness"; value: avatarController.sadness; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "surprise"; value: avatarController.surprise; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "empathy"; value: avatarController.empathy; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "interest"; value: avatarController.interest; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "fatigue"; value: avatarController.fatigue; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "motivation"; value: avatarController.motivation; when: avatar3dLoader.status === Loader.Ready }
                                            Binding { target: avatar3dLoader.item; property: "curiosity"; value: avatarController.curiosity; when: avatar3dLoader.status === Loader.Ready }
                                            AvatarPreview {
                                                anchors.fill: parent
                                                gender: profileController.avatarGender
                                                visible: avatar3dLoader.status !== Loader.Ready &&
                                                         (profileController.avatarGender !== "female" ||
                                                          (profileController.avatarPortrait === "cyber"
                                                            ? portraitTechImage.status !== Image.Ready
                                                            : portraitImage.status !== Image.Ready))
                                            }
                                            AnimatedImage {
                                                id: portraitTechImage
                                                anchors.fill: parent
                                                source: "qrc:/qt/qml/AutoMindAI/assistant_portrait_tech.gif"
                                                fillMode: Image.PreserveAspectCrop
                                                smooth: true
                                                cache: true
                                                playing: visible && !avatarController.reduceAnimationRate
                                                loops: AnimatedImage.Infinite
                                                visible: avatar3dLoader.status !== Loader.Ready &&
                                                         profileController.avatarGender === "female" &&
                                                         profileController.avatarPortrait === "cyber" &&
                                                         status === Image.Ready
                                            }
                                            Image {
                                                id: portraitImage
                                                anchors.fill: parent
                                                source: "qrc:/qt/qml/AutoMindAI/assistant_portrait.jpg"
                                                fillMode: Image.PreserveAspectCrop
                                                smooth: true
                                                cache: true
                                                visible: avatar3dLoader.status !== Loader.Ready &&
                                                         profileController.avatarGender === "female" &&
                                                         profileController.avatarPortrait === "classic" &&
                                                         !window.assistantPresentationActive && status === Image.Ready
                                            }
                                            AnimatedSprite {
                                                id: portraitThinkingAnimation
                                                anchors.fill: parent
                                                source: "qrc:/qt/qml/AutoMindAI/assistant_portrait_speaking.jpg"
                                                frameWidth: 80
                                                frameHeight: 73
                                                frameCount: 4
                                                frameRate: avatarController.reduceAnimationRate ? 2 : 8
                                                loops: AnimatedSprite.Infinite
                                                interpolate: true
                                                running: visible
                                                visible: avatar3dLoader.status !== Loader.Ready &&
                                                         profileController.avatarGender === "female" &&
                                                         profileController.avatarPortrait === "classic" &&
                                                         window.assistantPresentationActive
                                            }
                                        }
                                    }
                                    ColumnLayout { Layout.fillWidth: true; spacing: 7
                                        Text { text: "Добро пожаловать в AutoMindAI"; color: "#f2f5f9"; font.pixelSize: 25; font.bold: true; wrapMode: Text.WordWrap }
                                        Text { text: profileController.assistantName + " · " + profileController.language + " · " + profileController.communicationStyle; color: "#91a0b2"; font.pixelSize: 12 }
                                        Text { text: "Ваш цифровой помощник для автомобильной диагностики, анализа и настройки. Общайтесь текстом или голосом, управляйте моделями и подключёнными инструментами."; color: "#a9bad0"; font.pixelSize: 12; wrapMode: Text.WordWrap }
                                        Text { text: "Состояние ассистента: " + avatarController.activityText; color: "#91a0b2"; font.pixelSize: 10 }
                                        Text { text: "Режим устройства: " + avatarController.performanceTier + " · аватар " + (avatarController.avatarMode === "ThreeDimensional" ? "3D" : "2D") + " · нагрузка " + avatarController.resourcePressure + " · анимация " + (avatarController.reduceAnimationRate ? "снижена" : "обычная"); color: "#91a0b2"; font.pixelSize: 10 }
                                        Text {
                                            text: !avatar3dLoader.active ? "3D-просмотр не выбран" :
                                                  avatar3dLoader.status === Loader.Ready ? avatar3dLoader.item.modelLoadStatus :
                                                  avatar3dLoader.status === Loader.Loading ? "Подключение 3D-просмотра…" :
                                                  "Не удалось открыть компонент 3D-просмотра — используется резервный вид"
                                            color: avatar3dLoader.active && avatar3dLoader.status !== Loader.Ready && avatar3dLoader.status !== Loader.Loading ? "#e5ad75" : "#91a0b2"
                                            font.pixelSize: 10
                                            wrapMode: Text.WordWrap
                                            Layout.fillWidth: true
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text { text: "Эмоция"; color: "#91a0b2"; font.pixelSize: 10 }
                                            ComboBox {
                                                Layout.fillWidth: true
                                                model: ["Нейтральная", "Улыбка", "Хмурится", "Грусть", "Радость", "Плач", "Удивление", "Эмпатия", "Интерес", "Усталость", "Мотивация", "Любопытство"]
                                                onActivated: avatarController.setEmotion(["neutral", "smile", "frown", "sad", "happy", "crying", "surprise", "empathy", "interest", "fatigue", "motivation", "curiosity"][currentIndex])
                                            }
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text { text: "Ветер"; color: "#91a0b2"; font.pixelSize: 10 }
                                            Slider {
                                                Layout.fillWidth: true
                                                from: 0
                                                to: 1
                                                value: avatarController.windStrength
                                                onMoved: avatarController.setWindStrength(value)
                                            }
                                        }
                                        Text {
                                            text: profileController.avatarModelUrl.toString().length === 0
                                                  ? "3D-модель: файл не выбран"
                                                  : avatar3dLoader.status !== Loader.Ready
                                                    ? "3D-модель: сцена предпросмотра недоступна"
                                                    : avatar3dLoader.item.modelLoadStatus
                                            color: "#91a0b2"
                                            font.pixelSize: 10
                                            wrapMode: Text.WordWrap
                                            visible: profileController.avatarStyle === "stylized-3d" || profileController.avatarModelUrl.toString().length > 0
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Button { text: "Настроить аватар"; highlighted: true; onClicked: page = "assistant" }
                                            Button { text: "Открыть чат"; onClicked: page = "chat" }
                                        }
                                    }
                                }
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 66
                                radius: 14
                                color: "#0c1726"
                                border.color: "#243b55"
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 8
                                    Text { text: "ЭМОЦИЯ"; color: "#8294a9"; font.pixelSize: 9; font.bold: true }
                                    Button { text: "Нейтрально"; highlighted: avatarController.emotion === "neutral"; onClicked: avatarController.setEmotion("neutral") }
                                    Button { text: "Радость"; highlighted: avatarController.emotion === "happy"; onClicked: avatarController.setEmotion("happy") }
                                    Button { text: "Интерес"; highlighted: avatarController.emotion === "interest"; onClicked: avatarController.setEmotion("interest") }
                                    Button { text: "Удивление"; highlighted: avatarController.emotion === "surprise"; onClicked: avatarController.setEmotion("surprise") }
                                    Button { text: "Эмпатия"; highlighted: avatarController.emotion === "empathy"; onClicked: avatarController.setEmotion("empathy") }
                                    Button { text: "Усталость"; highlighted: avatarController.emotion === "fatigue"; onClicked: avatarController.setEmotion("fatigue") }
                                }
                            }
                            GridLayout { Layout.fillWidth: true; columns: width < 720 ? 1 : 2; rowSpacing: 12; columnSpacing: 12
                                FeatureCard { title: "Диагностика"; subtitle: "Рабочее место диагностики электронных систем автомобиля"; status: "ОТКРЫТЬ РАЗДЕЛ"; targetPage: "diagnostics"; onActivated: page = targetPage }
                                FeatureCard { title: "ECU / Прошивки"; subtitle: "Анализ блоков управления, Flash и EEPROM"; status: "ОТКРЫТЬ РАЗДЕЛ"; targetPage: "ecu"; onActivated: page = targetPage }
                                FeatureCard { title: "База знаний"; subtitle: "Документация, схемы, протоколы и заметки"; status: "ОТКРЫТЬ РАЗДЕЛ"; targetPage: "knowledge"; onActivated: page = targetPage }
                                FeatureCard { title: "Обучение ИИ"; subtitle: "Проверяемое пополнение базы знаний и обучение"; status: "ОТКРЫТЬ РАЗДЕЛ"; targetPage: "learning"; onActivated: page = targetPage }
                            }
                        }
                    }

                    // Placeholder for other pages
                    Rectangle {
                        Layout.fillWidth: true; Layout.fillHeight: true
                        radius: 16; color: "#162333"; border.color: "#2a4055"
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 22
                            spacing: 12
                            visible: page === "chat"
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "Диалог с AutoMindAI"; color: "#f1f5fa"; font.pixelSize: 22; font.bold: true }
                                Item { Layout.fillWidth: true }
                                Label { text: "Режим"; color: "#91a0b2"; font.pixelSize: 11 }
                                ComboBox {
                                    id: interactionModeBox
                                    model: ["Авто", "Диагностика", "Программирование", "Общение"]
                                    currentIndex: chatController.automaticMode ? 0 : chatController.interactionMode === "diagnostics" ? 1 : chatController.interactionMode === "programming" ? 2 : 3
                                    enabled: !chatController.busy && chatController.configured
                                    onActivated: function(index) {
                                        chatController.setInteractionMode(["auto", "diagnostics", "programming", "social"][index])
                                    }
                                }
                            }
                            Text { Layout.fillWidth: true; text: chatController.status; color: "#91a0b2"; font.pixelSize: 11; wrapMode: Text.WordWrap }
                            Text { text: chatController.automaticMode ? "Режим определяется автоматически по сообщению" : "Ручной режим: " + interactionModeBox.currentText; color: "#79b9bd"; font.pixelSize: 10 }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 112
                                radius: 9
                                color: "#182637"
                                border.color: chatController.devAgentConfigured ? "#31566a" : "#394654"
                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 5
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2
                                            Text {
                                                text: "DevAgent · APSDS / IPC"
                                                color: "#dce8f4"
                                                font.pixelSize: 11
                                                font.bold: true
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: chatController.devAgentStatus
                                                color: "#91a0b2"
                                                font.pixelSize: 10
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 2
                                                elide: Text.ElideRight
                                            }
                                        }
                                        Button {
                                            text: chatController.devAgentBusy ? "Запрос…" : "Проверить"
                                            enabled: chatController.devAgentConfigured && !chatController.devAgentBusy
                                            onClicked: chatController.checkDevAgent()
                                        }
                                        Button {
                                            text: "Цели"
                                            enabled: chatController.devAgentConfigured && !chatController.devAgentBusy
                                            onClicked: chatController.listDevAgentGoals()
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        TextField {
                                            id: devAgentGoalIdField
                                            Layout.fillWidth: true
                                            placeholderText: "Goal ID"
                                            selectByMouse: true
                                        }
                                        Button {
                                            text: "Аудит"
                                            enabled: chatController.devAgentConfigured && !chatController.devAgentBusy
                                            onClicked: chatController.requestDevAgentWorkspaceAudit()
                                        }
                                        Button {
                                            text: "Сверить"
                                            enabled: chatController.devAgentConfigured &&
                                                     !chatController.devAgentBusy &&
                                                     devAgentGoalIdField.text.trim().length > 0
                                            onClicked: chatController.reconcileDevAgentEngineeringGoal(
                                                devAgentGoalIdField.text.trim())
                                        }
                                        Button {
                                            text: "Одобрить"
                                            enabled: chatController.devAgentConfigured &&
                                                     !chatController.devAgentBusy &&
                                                     devAgentGoalIdField.text.trim().length > 0
                                            onClicked: chatController.authorizeDevAgentStep(
                                                devAgentGoalIdField.text.trim(), "workspace-audit")
                                        }
                                    }
                                }
                            }
                            ListView {
                                id: chatList
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                clip: true
                                spacing: 10
                                model: chatController.messages
                                delegate: Rectangle {
                                    width: chatList.width
                                    implicitHeight: messageColumn.implicitHeight + 22
                                    radius: 10
                                    color: modelData.role === "Ошибка" ? "#3a252b" : modelData.role === "Вы" ? "#193d50" : "#202d3b"
                                    ColumnLayout {
                                        id: messageColumn
                                        anchors.fill: parent
                                        anchors.margins: 11
                                        spacing: 5
                                        Text { text: modelData.role; color: "#8fb8f5"; font.pixelSize: 10; font.bold: true }
                                        Text { Layout.fillWidth: true; text: modelData.content; color: "#e5ebf3"; font.pixelSize: 12; wrapMode: Text.Wrap }
                                    }
                                }
                                onCountChanged: Qt.callLater(function() { positionViewAtEnd() })
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                TextArea {
                                    id: chatInput
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 76
                                    placeholderText: "Опиши неисправность, симптомы или задай технический вопрос…"
                                    wrapMode: TextArea.Wrap
                                    enabled: !chatController.busy
                                }
                                Button {
                                    text: chatController.busy ? "Отправка…" : "Отправить"
                                    highlighted: true
                                    enabled: !chatController.busy && chatInput.text.trim().length > 0
                                    onClicked: {
                                        updateAvatarMoodFromUserText(chatInput.text)
                                        chatController.sendMessage(chatInput.text)
                                        chatInput.clear()
                                    }
                                }
                                Button { text: "Очистить"; enabled: !chatController.busy; onClicked: chatController.clearHistory() }
                            }
                        }
                        Dialog {
                            id: deleteMemoryDialog
                            title: "Удалить запись памяти?"
                            modal: true
                            width: 360
                            property string recordId: ""
                            contentItem: Text {
                                text: "Это действие удалит запись из локальной базы памяти. Продолжить?"
                                color: "#dce5ef"
                                wrapMode: Text.WordWrap
                            }
                            footer: RowLayout {
                                Button { text: "Отмена"; onClicked: deleteMemoryDialog.close() }
                                Button {
                                    text: "Подтвердить удаление"
                                    highlighted: true
                                    onClicked: {
                                        if (chatController.deleteMemoryRecord(deleteMemoryDialog.recordId, true)) {
                                            memoryPanel.memoryItems = chatController.memoryRecords(memorySearch.text)
                                            if (memoryPanel.selectedId === deleteMemoryDialog.recordId) memoryPanel.clearEditor()
                                        }
                                        deleteMemoryDialog.close()
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            id: memoryPanel
                            anchors.fill: parent
                            anchors.margins: 22
                            spacing: 14
                            visible: page === "memory"
                            property string selectedId: ""
                            property var memoryItems: chatController.memoryRecords("")
                            property var candidateItems: chatController.pendingMemoryCandidates()
                            function clearEditor() {
                                selectedId = ""
                                memoryTitle.text = ""
                                memoryContent.text = ""
                            }
                            Connections {
                                target: chatController
                                function onMemoryRecordsChanged() {
                                    memoryPanel.memoryItems = chatController.memoryRecords(memorySearch.text)
                                }
                                function onMemoryCandidatesChanged() {
                                    memoryPanel.candidateItems = chatController.pendingMemoryCandidates()
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Text { text: "Память AutoMindAI"; color: "#f1f5fa"; font.pixelSize: 22; font.bold: true }
                                Item { Layout.fillWidth: true }
                                Button { text: "Новая запись"; onClicked: memoryPanel.clearEditor() }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "Здесь хранятся только подтверждённые записи. Сохранение и удаление требуют отдельного действия пользователя."
                                color: "#91a0b2"
                                wrapMode: Text.WordWrap
                                font.pixelSize: 11
                            }
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: memoryPanel.candidateItems.length > 0 ? 150 : 0
                                visible: memoryPanel.candidateItems.length > 0
                                radius: 10
                                color: "#182637"
                                border.color: "#8a7040"
                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 6
                                    Text {
                                        text: "Предложения из диалога · " + memoryPanel.candidateItems.length
                                        color: "#e9c77c"
                                        font.pixelSize: 12
                                        font.bold: true
                                    }
                                    ListView {
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        clip: true
                                        spacing: 5
                                        model: memoryPanel.candidateItems
                                        delegate: RowLayout {
                                            width: ListView.view.width
                                            spacing: 8
                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2
                                                Text {
                                                    text: modelData.changeKind + " · " + modelData.title
                                                    color: "#e8eef5"
                                                    font.pixelSize: 10
                                                    font.bold: true
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: modelData.content + " — " + modelData.explanation
                                                    color: "#a9b8c9"
                                                    font.pixelSize: 9
                                                    wrapMode: Text.WordWrap
                                                    maximumLineCount: 2
                                                    elide: Text.ElideRight
                                                }
                                            }
                                            Button {
                                                text: "Сохранить"
                                                enabled: !chatController.busy
                                                onClicked: chatController.approveMemoryCandidate(modelData.id)
                                            }
                                            Button {
                                                text: "Отклонить"
                                                enabled: !chatController.busy
                                                onClicked: chatController.rejectMemoryCandidate(modelData.id)
                                            }
                                        }
                                    }
                                }
                            }
                            TextField {
                                id: memorySearch
                                Layout.fillWidth: true
                                placeholderText: "Поиск по названию, тексту и тегам…"
                                onTextChanged: memoryPanel.memoryItems = chatController.memoryRecords(text)
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: 14
                                Rectangle {
                                    Layout.preferredWidth: 340
                                    Layout.fillHeight: true
                                    radius: 10
                                    color: "#101b28"
                                    border.color: "#2a4055"
                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 10
                                        Text { text: "Записи: " + memoryPanel.memoryItems.length; color: "#a9b8c9"; font.pixelSize: 11 }
                                        ListView {
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            clip: true
                                            spacing: 6
                                            model: memoryPanel.memoryItems
                                            delegate: Button {
                                                width: ListView.view.width
                                                height: 66
                                                flat: true
                                                highlighted: memoryPanel.selectedId === modelData.id
                                                contentItem: Column {
                                                    spacing: 4
                                                    Text { width: parent.width; text: modelData.title; color: "#e8eef5"; font.pixelSize: 12; font.bold: true; elide: Text.ElideRight }
                                                    Text { width: parent.width; text: modelData.content; color: "#91a0b2"; font.pixelSize: 10; elide: Text.ElideRight }
                                                }
                                                onClicked: {
                                                    memoryPanel.selectedId = modelData.id
                                                    memoryTitle.text = modelData.title
                                                    memoryContent.text = modelData.content
                                                }
                                            }
                                        }
                                        Text {
                                            visible: memoryPanel.memoryItems.length === 0
                                            Layout.fillWidth: true
                                            text: "Записей пока нет. Добавь первую вручную или сохрани подтверждённую информацию."
                                            color: "#8191a4"
                                            wrapMode: Text.WordWrap
                                            font.pixelSize: 11
                                        }
                                    }
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    radius: 10
                                    color: "#101b28"
                                    border.color: "#2a4055"
                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 10
                                        Text {
                                            text: memoryPanel.selectedId.length ? "Редактирование записи" : "Новая запись памяти"
                                            color: "#f1f5fa"
                                            font.pixelSize: 16
                                            font.bold: true
                                        }
                                        Label { text: "Название"; color: "#91a0b2" }
                                        TextField { id: memoryTitle; Layout.fillWidth: true; placeholderText: "Например: Предпочтения диагностики" }
                                        Label { text: "Содержание"; color: "#91a0b2" }
                                        TextArea {
                                            id: memoryContent
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            placeholderText: "Текст, который AutoMindAI должен учитывать…"
                                            wrapMode: TextArea.Wrap
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Item { Layout.fillWidth: true }
                                            Button {
                                                text: "Удалить"
                                                visible: memoryPanel.selectedId.length > 0
                                                onClicked: {
                                                    deleteMemoryDialog.recordId = memoryPanel.selectedId
                                                    deleteMemoryDialog.open()
                                                }
                                            }
                                            Button {
                                                text: "Подтвердить и сохранить"
                                                highlighted: true
                                                enabled: memoryTitle.text.trim().length > 0 && memoryContent.text.trim().length > 0
                                                onClicked: {
                                                    if (chatController.saveMemoryRecord(memoryPanel.selectedId, memoryTitle.text,
                                                                                        memoryContent.text, true)) {
                                                        memoryPanel.clearEditor()
                                                        memoryPanel.memoryItems = chatController.memoryRecords(memorySearch.text)
                                                    }
                                                }
                                            }
                                        }
                                        Text { Layout.fillWidth: true; text: chatController.status; color: "#91a0b2"; wrapMode: Text.WordWrap; font.pixelSize: 10 }
                                    }
                                }
                            }
                        }

                        Flickable {
                            anchors.fill: parent
                            anchors.margins: window.compactLayout ? 14 : 22
                            clip: true
                            contentWidth: width
                            contentHeight: sectionContent.implicitHeight
                            visible: page !== "chat" && page !== "memory"
                            ColumnLayout {
                                id: sectionContent
                                width: parent.width
                                spacing: 18

                                RowLayout {
                                    Layout.fillWidth: true
                                    ColumnLayout {
                                        spacing: 4
                                        Text { text: pageTitle(); color: "#f1f5fa"; font.pixelSize: 23; font.bold: true }
                                        Text {
                                            text: page === "diagnostics" ? "Рабочее место диагностики электронных систем автомобиля"
                                                : page === "ecu" ? "Анализ блоков управления, Flash и EEPROM"
                                                : page === "knowledge" ? "Техническая документация и накопленные материалы"
                                                : page === "learning" ? "Памятка задач, правил и критериев завершения обучения"
                                                : page === "backup" ? "Зашифрованные копии, проверка целостности и восстановление"
                                                : page === "builds" ? "Установочные пакеты, версии и результаты сборки"
                                                : "Параметры приложения и персонализация"
                                            color: "#91a0b2"; font.pixelSize: 11
                                        }
                                    }
                                    Item { Layout.fillWidth: true }
                                    Rectangle {
                                        radius: 9; color: "#142b2e"; border.color: "#28585b"
                                        width: 116; height: 30
                                        RowLayout {
                                            anchors.centerIn: parent; spacing: 7
                                            Rectangle { width: 6; height: 6; radius: 3; color: "#d3a65c" }
                                            Text { text: "ЭТАП РАЗРАБОТКИ"; color: "#b8d5d4"; font.pixelSize: 8; font.bold: true }
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 12
                                    visible: page === "builds"

                                    Rectangle {
                                        Layout.fillWidth: true
                                        radius: 12
                                        color: "#142333"
                                        border.color: "#29445c"
                                        implicitHeight: registryHeader.implicitHeight + 32
                                        ColumnLayout {
                                            id: registryHeader
                                            anchors.fill: parent
                                            anchors.margins: 16
                                            spacing: 9
                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text { text: "Каталог установочных пакетов"; color: "#f1f5fa"; font.pixelSize: 17; font.bold: true }
                                                Item { Layout.fillWidth: true }
                                                Button { text: "Обновить"; onClicked: artifactRegistryController.refresh() }
                                                Button { text: window.showArtifactHistory ? "Скрыть историю" : "История"; onClicked: window.showArtifactHistory = !window.showArtifactHistory }
                                                Button { text: "Папка реестра"; onClicked: artifactRegistryFolderDialog.open() }
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: artifactRegistryController.status
                                                color: "#b8c8d8"; font.pixelSize: 11; wrapMode: Text.WordWrap
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: "Хранилище: " + artifactRegistryController.registryDirectory
                                                color: "#8198ad"; font.pixelSize: 10; wrapMode: Text.WrapAnywhere
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: "Текущим считается только артефакт со статусом passed, существующим файлом и совпадающим размером. pending/failed остаются в истории и не заменяют текущую версию."
                                                color: "#aab8c7"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                            }
                                        }
                                    }

                                    Repeater {
                                        model: artifactRegistryController.artifacts.filter(function(item) {
                                            return item.isCurrent || item.validation !== "passed" || !item.available || window.showArtifactHistory
                                        })
                                        delegate: Rectangle {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            radius: 10
                                            color: modelData.isCurrent ? "#172f35" : "#14202d"
                                            border.color: modelData.isCurrent ? "#397c78" : "#29445c"
                                            implicitHeight: artifactCardContent.implicitHeight + 24
                                            ColumnLayout {
                                                id: artifactCardContent
                                                anchors.fill: parent
                                                anchors.margins: 12
                                                spacing: 6
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    Text {
                                                        Layout.fillWidth: true
                                                        text: modelData.filename + " · " + modelData.platform.toUpperCase() + " / " + modelData.channel.toUpperCase()
                                                        color: "#f1f5fa"; font.pixelSize: 13; font.bold: true
                                                        elide: Text.ElideMiddle
                                                    }
                                                    Text {
                                                        text: modelData.isCurrent ? "ТЕКУЩАЯ ВЕРСИЯ"
                                                            : (!modelData.available ? "ФАЙЛ НЕ НАЙДЕН"
                                                            : modelData.validation === "passed" && modelData.publication === "superseded" ? "УСТАРЕВШАЯ СБОРКА · В ИСТОРИИ"
                                                            : modelData.validation === "passed" ? "ПРОВЕРЕНА · В ИСТОРИИ"
                                                            : modelData.validation === "failed" ? "ОШИБКА"
                                                            : "ОЖИДАЕТ ПРОВЕРКИ")
                                                        color: modelData.isCurrent ? "#79d4c3"
                                                            : (!modelData.available || modelData.validation === "failed" ? "#e39a8b" : "#e4b66d")
                                                        font.pixelSize: 9; font.bold: true
                                                    }
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: "Версия " + modelData.version + " · " + (modelData.sizeBytes >= 1073741824 ? (modelData.sizeBytes / 1073741824).toFixed(2) + " GB" : modelData.sizeBytes >= 1048576 ? (modelData.sizeBytes / 1048576).toFixed(2) + " MB" : modelData.sizeBytes > 0 ? (modelData.sizeBytes / 1024).toFixed(1) + " KB" : "размер недоступен") + " · " + modelData.registeredAt
                                                    color: "#aab8c7"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: "SHA-256: " + modelData.sha256
                                                    color: "#8198ad"; font.pixelSize: 9; wrapMode: Text.WrapAnywhere
                                                }
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    Text {
                                                        Layout.fillWidth: true
                                                        text: "Исходники: " + modelData.sourceRevision
                                                        color: "#8198ad"; font.pixelSize: 9; elide: Text.ElideMiddle
                                                    }
                                                    Button {
                                                        text: "Открыть расположение"
                                                        enabled: modelData.available
                                                        onClicked: artifactRegistryController.openArtifactLocation(modelData.id)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        visible: artifactRegistryController.artifacts.filter(function(item) {
                                            return item.isCurrent || item.validation !== "passed" || !item.available || window.showArtifactHistory
                                        }).length === 0
                                        text: artifactRegistryController.artifactCount === 0
                                            ? "В выбранном реестре пока нет установочных пакетов. После запуска assembleDebug или assembleRelease Gradle зарегистрирует APK автоматически."
                                            : "Нет текущих или ожидающих сборок. Предыдущие успешные выпуски сохранены в истории."
                                        color: "#aab8c7"; font.pixelSize: 11; wrapMode: Text.WordWrap
                                    }
                                }

                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: width > 720 ? 2 : 1
                                    columnSpacing: 14
                                    rowSpacing: 14
                                    visible: page === "diagnostics"
                                    FeatureCard {
                                        title: "Подключение автомобиля"
                                        subtitle: "Подготовка рабочего места для диагностического адаптера и связи с электронными блоками."
                                        status: "ИНТЕГРАЦИЯ ОБОРУДОВАНИЯ — В РАЗРАБОТКЕ"
                                    }
                                    FeatureCard {
                                        title: "Идентификация блоков"
                                        subtitle: "Предусмотрено место для маркировки ECU, аппаратных и программных номеров."
                                        status: "ЧТЕНИЕ ДАННЫХ ЕЩЁ НЕ ПОДКЛЮЧЕНО"
                                    }
                                    FeatureCard {
                                        title: "Параметры и ошибки"
                                        subtitle: "Будущая рабочая область для DTC, текущих параметров и стоп-кадров."
                                        status: "ФУНКЦИЯ НЕ РЕАЛИЗОВАНА"
                                    }
                                    FeatureCard {
                                        title: "Отчёт диагностики"
                                        subtitle: "Планируется сводка измерений, найденных неисправностей и рекомендаций."
                                        status: "ФУНКЦИЯ НЕ РЕАЛИЗОВАНА"
                                    }
                                }



                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: width > 720 ? 2 : 1
                                    columnSpacing: 14
                                    rowSpacing: 14
                                    visible: page === "ecu"
                                    FeatureCard {
                                        title: "Flash"
                                        subtitle: "Рабочая область для чтения, сравнения и анализа файлов прошивок."
                                        status: "ОБРАБОТЧИКИ ФАЙЛОВ В РАЗРАБОТКЕ"
                                    }
                                    FeatureCard {
                                        title: "EEPROM"
                                        subtitle: "Поддержка семейств микросхем и просмотр дампов будет добавлена отдельно."
                                        status: "ФУНКЦИЯ НЕ РЕАЛИЗОВАНА"
                                    }
                                    FeatureCard {
                                        title: "WinOLS / карты"
                                        subtitle: "Предусмотрено место для карт калибровок, описаний и сравнения областей."
                                        status: "ИНТЕГРАЦИЯ НЕ ПОДКЛЮЧЕНА"
                                    }
                                    FeatureCard {
                                        title: "DAMOS / A2L"
                                        subtitle: "Будущие инструменты создания и проверки описаний измеряемых величин."
                                        status: "ФУНКЦИЯ НЕ РЕАЛИЗОВАНА"
                                    }
                                }



                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: width > 720 ? 2 : 1
                                    columnSpacing: 14
                                    rowSpacing: 14
                                    visible: page === "knowledge"
                                    FeatureCard {
                                        title: "Техническая документация"
                                        subtitle: "Раздел для руководств, электрических схем и технических бюллетеней."
                                        status: "ИНТЕРФЕЙС РАЗДЕЛА"
                                    }
                                    FeatureCard {
                                        title: "Локальная база знаний"
                                        subtitle: "Материалы и заметки для контекста ответов ИИ-ассистента."
                                        status: "ХРАНЕНИЕ В ЯДРЕ ЕСТЬ · УПРАВЛЕНИЕ В РАЗРАБОТКЕ"
                                    }
                                    FeatureCard {
                                        title: "Файлы и проекты"
                                        subtitle: "Будущий каталог диагностических сессий, дампов и связанных документов."
                                        status: "ФУНКЦИЯ НЕ РЕАЛИЗОВАНА"
                                    }
                                    FeatureCard {
                                        title: "Проверка материалов"
                                        subtitle: "Планируется проверка источников, версий и целостности добавленных файлов."
                                        status: "ФУНКЦИЯ НЕ РЕАЛИЗОВАНА"
                                    }
                                }



                                GridLayout {
                                    Layout.fillWidth: true
                                    columns: width > 720 ? 2 : 1
                                    columnSpacing: 14
                                    rowSpacing: 14
                                    visible: page === "learning"
                                    FeatureCard { title: "1. Изучать технологии"; subtitle: "Вести каталог C++20/23, Python, CMake, Qt/QML, Unreal C++, C#, JavaScript/TypeScript, SQL, Bash и PowerShell. Отслеживать версии и совместимость."; status: "ПОСТОЯННОЕ ИССЛЕДОВАНИЕ"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "2. Пополнять базу знаний"; subtitle: "Использовать официальные и проверенные источники. Сохранять ссылки, даты, версии, лицензии и контрольные суммы. Устаревшие сведения помечать и перепроверять."; status: "ИСТОЧНИКИ ОБЯЗАТЕЛЬНЫ"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "3. Практиковаться в песочнице"; subtitle: "Начальная квота — 2 ГиБ на диске. Расширять только в заданных пределах и при достаточном свободном месте. Исходники — read-only, сеть выключена по умолчанию, CPU/RAM/диск/время ограничены."; status: "КВОТА-ПОЛИТИКА ГОТОВА · ИЗОЛЯЦИЯ В РАЗРАБОТКЕ"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "4. Проверять каждое изменение"; subtitle: "Сборка доступных компонентов, unit/integration/regression-тесты, аудит безопасности, сравнение с базовой версией. Ошибки исправлять и повторять тесты."; status: "НЕПРОВЕРЕННОЕ НЕ СЧИТАТЬ ГОТОВЫМ"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "5. Улучшать ИИ безопасно"; subtitle: "Сначала улучшать знания, инструменты и адаптеры. Кандидаты моделей и промптов сравнивать на фиксированных тестах; версии хранить, откат обеспечивать. Не менять базовую модель бесконтрольно."; status: "КАНДИДАТ → ОЦЕНКА → ОТКАТ"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "6. Обращаться к другим ИИ"; subtitle: "При низкой уверенности, конфликте источников или повторной ошибке получать независимую оценку. Передавать минимум данных; приватное — только по разрешённой политике."; status: "ПРИВАТНОСТЬ И ПРОВЕРКА"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "7. Беречь память и данные"; subtitle: "Разделять личную память, технические знания, историю, документы и кеш. Устаревшее сначала архивировать. Автоматически очищать только временный кеш; не удалять канонические данные и backup."; status: "СОХРАННОСТЬ ДАННЫХ"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "8. Работать в фоне"; subtitle: "Сохранять контрольные точки и возобновлять задачи после перезапуска. Чат, голос, аватар и диагностика важнее обучения. При перегреве, нехватке ресурсов или активной диагностике — пауза/снижение нагрузки."; status: "ПОЛИТИКА ДОПУСКА ГОТОВА · ИСПОЛНИТЕЛЬ НЕ ПОДКЛЮЧЁН"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "9. Ждать подтверждения создателя"; subtitle: "До отдельного подтверждения конкретного изменения нельзя менять production-код, модель, веса, промпты, конфигурацию, зависимости и права ОС; передавать приватные данные; удалять постоянную память; выполнять merge/release."; status: "ОЧЕРЕДЬ APPROVAL ГОТОВА · КОНВЕЙЕР ПОДКЛЮЧИТЬ"; Layout.preferredHeight: 150 }
                                    FeatureCard { title: "10. Вести прозрачный журнал"; subtitle: "Показывать задачу, статус, источники, расход ресурсов, ошибки, результаты тестов и ожидающие подтверждения. Невыполнимые проверки указывать отдельно."; status: "ОТЧЁТНОСТЬ"; Layout.preferredHeight: 150 }
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    radius: 12
                                    color: "#142536"
                                    border.color: "#31566a"
                                    implicitHeight: learningControls.implicitHeight + 28
                                    ColumnLayout {
                                        id: learningControls
                                        anchors.fill: parent
                                        anchors.margins: 14
                                        spacing: 10
                                        RowLayout {
                                            Layout.fillWidth: true
                                            Text {
                                                Layout.fillWidth: true
                                                text: "Разрешить фоновые исследования"
                                                color: "#e5ebf3"; font.pixelSize: 12; font.bold: true
                                            }
                                            Switch {
                                                checked: learningController.enabled
                                                onToggled: learningController.setEnabled(checked)
                                            }
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: learningController.status
                                            color: "#c5d0dc"; font.pixelSize: 11; wrapMode: Text.WordWrap
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: learningController.quotaDescription
                                            color: "#d3a65c"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                        }
                                        Rectangle {
                                            Layout.fillWidth: true
                                            radius: 8
                                            color: "#101c29"
                                            border.color: "#31566a"
                                            implicitHeight: trainingControls.implicitHeight + 20
                                            ColumnLayout {
                                                id: trainingControls
                                                anchors.fill: parent
                                                anchors.margins: 10
                                                spacing: 7
                                                Text {
                                                    text: "Локальный Training Engine (SFT / DPO)"
                                                    color: "#e5ebf3"; font.pixelSize: 12; font.bold: true
                                                }
                                                TextField {
                                                    id: trainingGatewayUrl
                                                    Layout.fillWidth: true
                                                    text: "http://127.0.0.1:8765"
                                                    placeholderText: "Training Gateway URL (только loopback HTTP)"
                                                }
                                                TextField {
                                                    id: trainingApiKey
                                                    Layout.fillWidth: true
                                                    placeholderText: "API key (не сохраняется в настройках)"
                                                    echoMode: TextInput.Password
                                                }
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    TextField {
                                                        id: trainingDatasetPath
                                                        Layout.fillWidth: true
                                                        placeholderText: "Путь к синтетическому JSONL dataset"
                                                    }
                                                    Button {
                                                        text: "Файл"
                                                        onClicked: trainingDatasetDialog.open()
                                                    }
                                                }
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    ComboBox {
                                                        id: trainingMode
                                                        Layout.fillWidth: true
                                                        model: ["sft", "dpo"]
                                                    }
                                                    TextField {
                                                        id: trainingBaseModel
                                                        Layout.fillWidth: true
                                                        text: "Qwen/Qwen2.5-0.5B-Instruct"
                                                        placeholderText: "Allowlisted model ID или локальный путь"
                                                    }
                                                }
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    CheckBox { id: trainingUseQLoRA; text: "QLoRA (CUDA)" }
                                                    Label { text: "Epochs" }
                                                    SpinBox { id: trainingEpochs; from: 1; to: 10; value: 1 }
                                                    Label { text: "LoRA rank" }
                                                    SpinBox { id: trainingRank; from: 1; to: 256; value: 16 }
                                                }
                                                RowLayout {
                                                    Layout.fillWidth: true
                                                    TextField {
                                                        id: trainingLearningRate
                                                        Layout.fillWidth: true
                                                        text: "0.0002"
                                                        validator: DoubleValidator { bottom: 0.0000001; top: 0.01; notation: DoubleValidator.StandardNotation }
                                                        placeholderText: "Learning rate"
                                                    }
                                                    Button {
                                                        text: "Запустить обучение"
                                                        enabled: learningController.enabled && trainingDatasetPath.text.length > 0
                                                        onClicked: {
                                                            if (!learningController.setTrainingGatewayUrl(trainingGatewayUrl.text)) {
                                                                window.trainingStatusText = "Отклонён адрес: разрешён только localhost/127.0.0.1/::1."
                                                                return
                                                            }
                                                            if (!learningController.setTrainingApiKey(trainingApiKey.text)) {
                                                                window.trainingStatusText = "API key должен содержать минимум 32 символа."
                                                                return
                                                            }
                                                            trainingApiKey.clear()
                                                            learningController.startTraining(trainingMode.currentText,
                                                                trainingDatasetPath.text, trainingBaseModel.text,
                                                                trainingUseQLoRA.checked, trainingEpochs.value,
                                                                Number(trainingLearningRate.text), trainingRank.value)
                                                        }
                                                    }
                                                }
                                                ProgressBar {
                                                    Layout.fillWidth: true
                                                    from: 0; to: 100
                                                    value: window.trainingProgressValue
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: window.trainingStatusText
                                                    color: "#c5d0dc"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                                }
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: "Обучение принимает только синтетические данные с manifest SHA-256 и отдельным datasets/eval.jsonl. Кандидат не активируется автоматически."
                                                    color: "#d3a65c"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                                }
                                            }
                                        }
                                        Text {
                                            text: "Ожидающие подтверждения"
                                            color: "#e5ebf3"; font.pixelSize: 11; font.bold: true
                                        }
                                        Repeater {
                                            model: learningController.pendingApprovals
                                            delegate: RowLayout {
                                                Layout.fillWidth: true
                                                Text {
                                                    Layout.fillWidth: true
                                                    text: modelData.id + ": " + modelData.summary
                                                    color: "#c5d0dc"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                                }
                                                Button {
                                                    text: "Разрешить"
                                                    onClicked: learningController.approveChange(modelData.id)
                                                }
                                                Button {
                                                    text: "Отклонить"
                                                    onClicked: learningController.rejectChange(modelData.id)
                                                }
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: learningRules.implicitHeight + 32
                                    radius: 12; color: "#172333"; border.color: "#8a6835"
                                    ColumnLayout {
                                        id: learningRules
                                        anchors.fill: parent; anchors.margins: 16; spacing: 8
                                        Text { text: "НЕИЗМЕНЯЕМЫЕ ПРАВИЛА"; color: "#e5bd78"; font.pixelSize: 11; font.bold: true }
                                        Text {
                                            Layout.fillWidth: true
                                            color: "#c5d0dc"; font.pixelSize: 11; wrapMode: Text.WordWrap
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: "Статус: контроллер и политики подключены. Исполнитель фоновых задач, жёсткая изоляция песочницы и полный конвейер обучения ещё не реализованы."
                                            color: "#d3a65c"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                        }
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 14
                                    visible: page === "backup"

                                    FeatureCard {
                                        title: "Защита резервных копий"
                                        subtitle: "Новые снимки шифруются AES-256-GCM. На Windows ключ защищён DPAPI текущего пользователя. Старые V2-копии остаются доступными для восстановления."
                                        status: backupController.status
                                        Layout.preferredHeight: 128
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text { text: "Исходная папка"; color: "#e5ebf3"; font.pixelSize: 12; font.bold: true }
                                        Text {
                                            Layout.fillWidth: true
                                            text: backupController.sourceRoot
                                            color: "#91a0b2"; font.pixelSize: 10
                                            elide: Text.ElideMiddle
                                        }
                                        Button { text: "Выбрать"; onClicked: backupSourceFolderDialog.open() }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text { text: "Папка копий"; color: "#e5ebf3"; font.pixelSize: 12; font.bold: true }
                                        Text {
                                            Layout.fillWidth: true
                                            text: backupController.backupRoot
                                            color: "#91a0b2"; font.pixelSize: 10
                                            elide: Text.ElideMiddle
                                        }
                                        Button { text: "Выбрать"; onClicked: backupDestinationFolderDialog.open() }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        radius: 12; color: "#162333"; border.color: "#2a4055"
                                        implicitHeight: backupFilesColumn.implicitHeight + 28
                                        ColumnLayout {
                                            id: backupFilesColumn
                                            anchors.fill: parent; anchors.margins: 14; spacing: 8
                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text { text: "Файлы в списке резервирования"; color: "#f1f5fa"; font.pixelSize: 13; font.bold: true }
                                                Item { Layout.fillWidth: true }
                                                Button { text: "Добавить данные AutoMindAI"; onClicked: backupController.includeApplicationData() }
                                                Button { text: "Добавить файл"; onClicked: backupFilesDialog.open() }
                                            }
                                            Repeater {
                                                model: backupController.files
                                                delegate: RowLayout {
                                                    Layout.fillWidth: true
                                                    Text { Layout.fillWidth: true; text: modelData; color: "#aebccc"; font.pixelSize: 10; elide: Text.ElideMiddle }
                                                    Button { text: "Удалить"; onClicked: backupController.removeFile(index) }
                                                }
                                            }
                                            Text {
                                                visible: backupController.files.length === 0
                                                text: "Файлы не выбраны. Добавляйте только нужные данные; исходные файлы не удаляются."
                                                color: "#d3a65c"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Button {
                                            text: "Создать копию сейчас"
                                            highlighted: true
                                            enabled: backupController.files.length > 0
                                            onClicked: backupController.createSnapshot()
                                        }
                                        Button { text: "Обновить список"; onClicked: backupController.refreshSnapshots() }
                                        Item { Layout.fillWidth: true }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        ColumnLayout {
                                            Layout.fillWidth: true; spacing: 3
                                            Text { text: "Автоматическое резервирование"; color: "#e5ebf3"; font.pixelSize: 12; font.bold: true }
                                            Text { text: "Проверка выбранных файлов каждые 2 секунды. После изменения создаётся новая копия с небольшой задержкой."; color: "#91a0b2"; font.pixelSize: 10; wrapMode: Text.WordWrap }
                                        }
                                        Switch {
                                            checked: backupController.autoBackupEnabled
                                            enabled: backupController.files.length > 0
                                            onToggled: {
                                                if (!backupController.setAutoBackupEnabled(checked))
                                                    checked = backupController.autoBackupEnabled
                                            }
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text { text: "Хранить последних проверенных копий"; color: "#e5ebf3"; font.pixelSize: 11 }
                                        SpinBox {
                                            from: 1; to: 1000
                                            value: backupController.retentionCount
                                            onValueModified: backupController.setRetentionCount(value)
                                        }
                                        Text { text: "Повреждённые копии автоматически не удаляются."; color: "#91a0b2"; font.pixelSize: 10; wrapMode: Text.WordWrap; Layout.fillWidth: true }
                                    }

                                    Text { text: "История резервных копий"; color: "#f1f5fa"; font.pixelSize: 15; font.bold: true }
                                    Repeater {
                                        model: backupController.snapshots
                                        delegate: Rectangle {
                                            Layout.fillWidth: true
                                            implicitHeight: 62
                                            radius: 10; color: "#162333"; border.color: modelData.valid ? "#2a4055" : "#805b3d"
                                            RowLayout {
                                                anchors.fill: parent; anchors.margins: 10; spacing: 8
                                                ColumnLayout {
                                                    Layout.fillWidth: true; spacing: 3
                                                    Text { text: modelData.id; color: "#e5ebf3"; font.pixelSize: 10; elide: Text.ElideMiddle }
                                                    Text { text: modelData.valid ? ("Проверена · формат V" + modelData.version) : ("Ошибка проверки · " + modelData.errors); color: modelData.valid ? "#63c7a6" : "#d3a65c"; font.pixelSize: 9; elide: Text.ElideRight }
                                                }
                                                Button { text: "Проверить"; onClicked: backupController.verifySnapshot(modelData.id) }
                                                Button {
                                                    text: "Восстановить"
                                                    enabled: modelData.valid
                                                    onClicked: { restoreConfirmDialog.snapshotId = modelData.id; restoreConfirmDialog.open() }
                                                }
                                            }
                                        }
                                    }
                                    Text {
                                        visible: backupController.snapshots.length === 0
                                        text: "Пока нет резервных копий."
                                        color: "#91a0b2"; font.pixelSize: 10
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 14
                                    visible: page === "settings"
                                    FeatureCard {
                                        title: "Профиль ИИ-ассистента"
                                        subtitle: "Имя, внешний вид, язык, манера общения и голосовой профиль."
                                        status: "НАСТРОЙКИ ДОСТУПНЫ"
                                        Layout.preferredHeight: 118
                                    }
                                    FeatureCard {
                                        title: "Голосовой движок"
                                        subtitle: "Выбор локального синтезатора. Qwen3 доступен после отдельной установки модели."
                                        status: voiceController !== null ? voiceController.status : "АУДИО МОДУЛЬ НЕДОСТУПЕН"
                                        Layout.preferredHeight: 118
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text { text: "Движок"; color: "#e5ebf3"; font.pixelSize: 12 }
                                        ComboBox {
                                            Layout.preferredWidth: 180
                                            model: ["Canora", "Piper", "Qwen3-TTS"]
                                            currentIndex: voiceController === null ? 0 : (voiceController.engine === "piper" ? 1 : voiceController.engine === "qwen3" ? 2 : 0)
                                            onActivated: if (voiceController !== null) voiceController.setEngine(["canora", "piper", "qwen3"][currentIndex])
                                        }
                                        Item { Layout.fillWidth: true }
                                        Button {
                                            text: "Проверить"
                                            enabled: voiceController !== null && voiceController.enabled && !voiceController.speaking
                                            onClicked: voiceController.testVoice()
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            Text { text: "Голосовые ответы в профиле"; color: "#e5ebf3"; font.pixelSize: 12; font.bold: true }
                                            Text { text: "Разрешает или запрещает озвучивание ответов именно для текущего профиля."; color: "#91a0b2"; font.pixelSize: 10; wrapMode: Text.WordWrap }
                                        }
                                        Switch {
                                            checked: profileController.speechEnabled
                                            onToggled: profileController.speechEnabled = checked
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Button {
                                            text: "Сохранить настройки профиля"
                                            highlighted: true
                                            onClicked: {
                                                if (!profileController.saveProfile())
                                                    window.profileSaveStatusText = profileController.lastError
                                            }
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            text: window.profileSaveStatusText
                                            color: profileController.lastError.length > 0 ? "#ff8b8b" : "#91a0b2"
                                            font.pixelSize: 10
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 3
                                            Text { text: "Системный движок TTS"; color: "#e5ebf3"; font.pixelSize: 12; font.bold: true }
                                            Text {
                                                text: voiceController === null
                                                    ? "Аудиомодуль не собран в этой версии приложения."
                                                    : voiceController.outputEnabled
                                                        ? "Движок разрешён системной настройкой."
                                                        : "Движок выключен системной настройкой."
                                                color: "#91a0b2"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                            }
                                        }
                                        Switch {
                                            checked: voiceController !== null && voiceController.outputEnabled
                                            enabled: voiceController !== null
                                            onToggled: if (voiceController !== null) voiceController.outputEnabled = checked
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Text { text: "Скорость речи"; color: "#e5ebf3"; font.pixelSize: 12 }
                                        Slider {
                                            Layout.fillWidth: true
                                            from: 0.5; to: 2.0; stepSize: 0.1
                                            value: voiceController !== null ? voiceController.speed : 1.0
                                            enabled: voiceController !== null
                                            onMoved: if (voiceController !== null) voiceController.setSpeed(value)
                                        }
                                        Text { text: voiceController !== null ? voiceController.speed.toFixed(1) + "x" : "1.0x"; color: "#91a0b2"; font.pixelSize: 11 }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Button {
                                            text: "Изменить профиль ассистента"
                                            highlighted: true
                                            onClicked: page = "assistant"
                                        }
                                        Item { Layout.fillWidth: true }
                                    }
                                    FeatureCard {
                                        title: "Подключение ИИ"
                                        subtitle: chatController.configured
                                            ? "Локальный провайдер используется первым. Облако — только при отдельном разрешении."
                                            : "Проверь настройки локального провайдера."
                                        status: chatController.configured ? "LOCAL-FIRST AI" : "НЕ НАСТРОЕНО"
                                        Layout.preferredHeight: 118
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Text { text: "Разрешить облачный резерв"; color: "#e5ebf3"; font.pixelSize: 12; font.bold: true }
                                            Text {
                                                Layout.fillWidth: true
                                                text: "Если включено, при сбое локальной модели, высокой/критической нагрузке или недостаточном подтверждённом бюджете памяти история и текущий запрос могут быть отправлены выбранному облачному провайдеру. Нужен API-ключ в переменной окружения этого провайдера."
                                                color: "#91a0b2"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                            }
                                        }
                                        Switch {
                                            id: cloudFallbackSwitch
                                            checked: chatController.cloudFallbackEnabled
                                            enabled: !chatController.busy && chatController.cloudFallbackAvailable
                                            onToggled: {
                                                if (!chatController.setCloudFallbackEnabled(checked))
                                                    checked = chatController.cloudFallbackEnabled
                                            }
                                        }
                                    }
                                    FeatureCard {
                                        title: "Фоновая работа"
                                        subtitle: "AutoMindAI может оставаться запущенным в системном трее. Полный выход доступен из меню значка."
                                        status: trayController.available ? "СИСТЕМНЫЙ ТРЕЙ ДОСТУПЕН" : "СИСТЕМНЫЙ ТРЕЙ НЕДОСТУПЕН"
                                        Layout.preferredHeight: 118
                                    }
                                }

                                Text {
                                    visible: page === "diagnostics" || page === "ecu" || page === "knowledge"
                                    Layout.fillWidth: true
                                    text: "Важно: этот экран пока показывает структуру будущего модуля. Он не выполняет подключение к автомобилю, чтение или запись ECU и не изменяет файлы."
                                    color: "#d3a65c"; font.pixelSize: 10; wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    visible: page === "dashboard"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 66
                    radius: 16
                    color: "#0c1726"
                    border.color: "#285078"
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 10
                        TextField {
                            id: dashboardPrompt
                            Layout.fillWidth: true
                            placeholderText: "Скажите или введите запрос…"
                            enabled: !chatController.busy && chatController.configured
                            onAccepted: {
                                const request = text.trim()
                                if (request.length > 0) {
                                    updateAvatarMoodFromUserText(request)
                                    chatController.sendMessage(request)
                                    clear()
                                }
                            }
                        }
                        Button {
                            text: speechRecognitionController !== null && speechRecognitionController.listening ? "Стоп" : "Микрофон"
                            enabled: speechRecognitionController !== null &&
                                (!speechRecognitionController.busy || speechRecognitionController.listening) &&
                                !chatController.busy
                            highlighted: speechRecognitionController !== null && speechRecognitionController.listening
                            onClicked: {
                                if (speechRecognitionController === null) return
                                if (speechRecognitionController.listening) {
                                    speechRecognitionController.stopListening()
                                } else {
                                    if (voiceController !== null) voiceController.stop()
                                    speechRecognitionController.startListening()
                                }
                            }
                        }
                        Item {
                            Layout.preferredWidth: 78
                            Layout.preferredHeight: 38
                            visible: speechRecognitionController !== null
                            Row {
                                anchors.fill: parent
                                anchors.margins: 2
                                spacing: 2
                                Repeater {
                                    model: 15
                                    delegate: Rectangle {
                                        width: 3
                                        radius: 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        height: speechRecognitionController !== null && speechRecognitionController.listening
                                            ? 4 + Math.min(1, speechRecognitionController.inputLevel * 2.4) *
                                                (9 + 25 * Math.abs(Math.sin(index * 0.83)))
                                            : 4 + 8 * Math.abs(Math.sin(index * 0.83))
                                        color: speechRecognitionController !== null && speechRecognitionController.listening
                                            ? AutoMindTheme.accentBright : "#31577a"
                                        Behavior on height { NumberAnimation { duration: 90 } }
                                    }
                                }
                            }
                        }
                        Button {
                            text: chatController.busy ? "Обработка…" : "Отправить"
                            highlighted: true
                            enabled: !chatController.busy && chatController.configured && dashboardPrompt.text.trim().length > 0
                            onClicked: {
                                const request = dashboardPrompt.text.trim()
                                updateAvatarMoodFromUserText(request)
                                chatController.sendMessage(request)
                                dashboardPrompt.clear()
                            }
                        }
                        Button { text: "Чат"; onClicked: page = "chat" }
                    }
                }
            }

        }

        Rectangle {
            id: agentDock
            Layout.fillHeight: true
            Layout.preferredWidth: !window.agentPanelVisible ? 0 :
                                  window.agentPanelExpanded ? (window.compactLayout ? 252 : 304) : 54
            Layout.minimumWidth: !window.agentPanelVisible ? 0 :
                                 window.agentPanelExpanded ? (window.compactLayout ? 232 : 280) : 54
            visible: window.agentPanelVisible
            color: "#111a26"
            border.color: "#26384b"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: window.agentPanelExpanded ? (window.compactLayout ? 12 : 16) : 8
                spacing: 14

                RowLayout {
                    Layout.fillWidth: true
                    visible: window.agentPanelExpanded
                    Text {
                        text: "СТАТУС СИСТЕМЫ"
                        color: "#91a0b2"
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 1
                        Layout.fillWidth: true
                    }
                    ToolButton {
                        text: "›"
                        ToolTip.visible: hovered
                        ToolTip.text: "Свернуть панель"
                        onClicked: window.agentPanelExpanded = false
                    }
                    ToolButton {
                        text: "×"
                        ToolTip.visible: hovered
                        ToolTip.text: "Закрыть панель. Агент продолжит работу в фоне."
                        onClicked: window.agentPanelVisible = false
                    }
                }

                ToolButton {
                    visible: !window.agentPanelExpanded
                    Layout.alignment: Qt.AlignHCenter
                    text: "◉"
                    onClicked: window.agentPanelExpanded = true
                    ToolTip.visible: hovered
                    ToolTip.text: "Развернуть панель статуса системы"
                }

                Rectangle {
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    Layout.preferredHeight: 210
                    radius: 14
                    color: "#0d1822"
                    border.color: "#2a4055"
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 7
                        Text { text: "КОМПОНЕНТЫ"; color: "#718096"; font.pixelSize: 9; font.bold: true; font.letterSpacing: 1 }
                        StatusRow {
                            label: "Локальный ИИ"
                            value: chatController.configured ? "Настроен" : "Не настроен"
                            ok: chatController.configured
                        }
                        StatusRow {
                            label: "DevAgent"
                            value: chatController.devAgentBusy ? "Выполняет задачу" : chatController.devAgentConfigured ? "Настроен" : "Не настроен"
                            ok: chatController.devAgentConfigured
                        }
                        StatusRow {
                            label: "Голосовой ввод"
                            value: speechRecognitionController !== null ? speechRecognitionController.status : "Недоступен"
                            ok: speechRecognitionController !== null && componentStatusHealthy(speechRecognitionController.status)
                        }
                        StatusRow {
                            label: "Синтез речи"
                            value: voiceController === null ? "Недоступен" : voiceController.speaking ? "Говорит" : voiceController.enabled ? "Готов" : "Выключен"
                            ok: voiceController !== null && voiceController.enabled && componentStatusHealthy(voiceController.status)
                        }
                        StatusRow {
                            label: "Облачный резерв"
                            value: chatController.cloudFallbackAvailable ? (chatController.cloudFallbackEnabled ? "Разрешён" : "Доступен · выключен") : "Не настроен"
                            ok: chatController.cloudFallbackAvailable && chatController.cloudFallbackEnabled
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Button {
                                Layout.fillWidth: true
                                text: voiceController !== null && voiceController.speaking ? "Говорит…" : "Проверить TTS"
                                enabled: voiceController !== null && voiceController.enabled && !voiceController.speaking
                                onClicked: voiceController.testVoice()
                            }
                            Button {
                                Layout.fillWidth: true
                                text: "Остановить"
                                enabled: voiceController !== null && voiceController.speaking
                                onClicked: voiceController.stop()
                            }
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: window.agentPanelExpanded ? 178 : 1
                    visible: window.agentPanelExpanded
                    Rectangle {
                        anchors.fill: parent
                        radius: 14
                        color: "#0d1822"
                        border.color: "#2a4055"
                        clip: true
                        Loader {
                            id: dockAvatarLoader
                            anchors.fill: parent
                            active: window.agentPanelExpanded &&
                                avatarController.avatarMode === "ThreeDimensional" &&
                                (profileController.avatarStyle === "realistic-3d" ||
                                 profileController.avatarStyle === "stylized-3d" ||
                                 profileController.avatarModelUrl.toString().length > 0)
                            source: active ? "Avatar3D.qml" : ""
                        }
                        Binding { target: dockAvatarLoader.item; property: "gender"; value: profileController.avatarGender; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "modelSource"; value: profileController.avatarModelUrl; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "riggedModelSource"; value: avatarRiggedQmlUrl; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "eyeBlinkLeft"; value: avatarController.eyeBlinkLeft; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "eyeBlinkRight"; value: avatarController.eyeBlinkRight; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "pupilDilate"; value: avatarController.pupilDilate; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "gazeYaw"; value: avatarController.gazeYaw; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "gazePitch"; value: avatarController.gazePitch; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "browDownLeft"; value: avatarController.browDownLeft; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "browDownRight"; value: avatarController.browDownRight; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "browInnerUpLeft"; value: avatarController.browInnerUpLeft; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "browInnerUpRight"; value: avatarController.browInnerUpRight; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "mouthSmileLeft"; value: avatarController.mouthSmileLeft; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "mouthSmileRight"; value: avatarController.mouthSmileRight; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "mouthFrownLeft"; value: avatarController.mouthFrownLeft; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "mouthFrownRight"; value: avatarController.mouthFrownRight; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "jawOpen"; value: avatarController.jawOpen; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "mouthPucker"; value: avatarController.mouthPucker; when: dockAvatarLoader.status === Loader.Ready }
                         Binding { target: dockAvatarLoader.item; property: "cheekPuffLeft"; value: avatarController.cheekPuffLeft; when: dockAvatarLoader.status === Loader.Ready }
                         Binding { target: dockAvatarLoader.item; property: "cheekPuffRight"; value: avatarController.cheekPuffRight; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "tongueOut"; value: avatarController.tongueOut; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "tongueUp"; value: avatarController.tongueUp; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "tongueDown"; value: avatarController.tongueDown; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "tongueCurl"; value: avatarController.tongueCurl; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "activity"; value: avatarController.activity; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "emotion"; value: avatarController.emotion; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "windStrength"; value: avatarController.windStrength; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "lipSyncLevel"; value: avatarController.lipSyncLevel; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "joy"; value: avatarController.joy; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "sadness"; value: avatarController.sadness; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "surprise"; value: avatarController.surprise; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "empathy"; value: avatarController.empathy; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "interest"; value: avatarController.interest; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "fatigue"; value: avatarController.fatigue; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "motivation"; value: avatarController.motivation; when: dockAvatarLoader.status === Loader.Ready }
                        Binding { target: dockAvatarLoader.item; property: "curiosity"; value: avatarController.curiosity; when: dockAvatarLoader.status === Loader.Ready }
                        AvatarPreview {
                            anchors.centerIn: parent
                            width: 110
                            height: 150
                            gender: profileController.avatarGender
                            visible: dockAvatarLoader.status !== Loader.Ready &&
                                (profileController.avatarGender !== "female" ||
                                 (profileController.avatarPortrait === "cyber"
                                    ? dockTechPortrait.status !== Image.Ready
                                    : dockPortrait.status !== Image.Ready))
                        }
                        AnimatedImage {
                            id: dockTechPortrait
                            anchors.fill: parent
                            source: "qrc:/qt/qml/AutoMindAI/assistant_portrait_tech.gif"
                            fillMode: Image.PreserveAspectCrop
                            smooth: true
                            playing: visible && !avatarController.reduceAnimationRate
                            loops: AnimatedImage.Infinite
                            visible: window.agentPanelExpanded &&
                                dockAvatarLoader.status !== Loader.Ready &&
                                profileController.avatarGender === "female" &&
                                profileController.avatarPortrait === "cyber" && status === Image.Ready
                        }
                        Image {
                            id: dockPortrait
                            anchors.fill: parent
                            source: "qrc:/qt/qml/AutoMindAI/assistant_portrait.jpg"
                            fillMode: Image.PreserveAspectCrop
                            visible: dockAvatarLoader.status !== Loader.Ready &&
                                profileController.avatarGender === "female" &&
                                profileController.avatarPortrait === "classic" &&
                                !window.assistantPresentationActive && status === Image.Ready
                        }
                        AnimatedSprite {
                            id: dockPortraitAnimation
                            anchors.fill: parent
                            source: "qrc:/qt/qml/AutoMindAI/assistant_portrait_speaking.jpg"
                            frameWidth: 80
                            frameHeight: 73
                            frameCount: 4
                            frameRate: avatarController.reduceAnimationRate ? 2 : 8
                            loops: AnimatedSprite.Infinite
                            interpolate: true
                            running: visible
                            visible: window.agentPanelExpanded &&
                                dockAvatarLoader.status !== Loader.Ready &&
                                profileController.avatarGender === "female" &&
                                profileController.avatarPortrait === "classic" &&
                                window.assistantPresentationActive
                        }
                    }
                }

                Text {
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    text: "ТЕКУЩАЯ ЗАДАЧА · " + profileController.assistantName
                    color: "#d5deea"
                    font.pixelSize: 10
                    font.bold: true
                    wrapMode: Text.WordWrap
                }
                Text {
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    text: chatController.busy ? chatController.status : "Готов к работе. Введите запрос голосом или текстом."
                    color: "#91a0b2"
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
                Rectangle {
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    height: 1
                    color: "#26384b"
                }
                Text {
                    visible: window.agentPanelExpanded
                    text: "БЫСТРЫЙ ЗАПРОС"
                    color: "#718096"
                    font.pixelSize: 9
                    font.bold: true
                }
                TextField {
                    id: dockPrompt
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    placeholderText: "Введите запрос ассистенту…"
                    enabled: !chatController.busy && chatController.configured
                    onAccepted: {
                        if (text.trim().length > 0) {
                            updateAvatarMoodFromUserText(text)
                            chatController.sendMessage(text)
                            clear()
                        }
                    }
                }
                Button {
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    text: chatController.busy ? "Обработка…" : "Отправить запрос"
                    highlighted: true
                    enabled: !chatController.busy && chatController.configured &&
                        dockPrompt.text.trim().length > 0
                    onClicked: {
                        updateAvatarMoodFromUserText(dockPrompt.text)
                        chatController.sendMessage(dockPrompt.text)
                        dockPrompt.clear()
                    }
                }
                Button {
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    text: "Открыть полный чат"
                    onClicked: window.page = "chat"
                }
                Item { Layout.fillHeight: true }
                Text {
                    visible: window.agentPanelExpanded
                    Layout.fillWidth: true
                    text: chatController.configured
                        ? "Локальный AI-провайдер настроен"
                        : "AI-провайдер не настроен"
                    color: chatController.configured ? "#63c7a6" : "#d3a65c"
                    font.pixelSize: 9
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    // Lightweight desktop-side conversational tone adaptation.
    // The mood is inferred from the user's own message, not from assistant wording.
    property string lastDetectedUserMood: "neutral"

    function updateAvatarMoodFromUserText(userText) {
        var text = String(userText || "").toLocaleLowerCase()
        if (!text.trim()) return

        var rules = [
            { emotion: "sad", terms: ["груст", "печаль", "одинок", "расстро", "тяжело", "больно", "sad", "lonely", "upset"] },
            { emotion: "surprise", terms: ["удив", "неожидан", "ого", "ничего себе", "не может быть", "wow", "surpris"] },
            { emotion: "fatigue", terms: ["устал", "устала", "выгор", "нет сил", "измотан", "tired", "exhausted"] },
            { emotion: "empathy", terms: ["страшно", "тревож", "пережива", "сочувств", "помоги", "afraid", "anxious", "worried"] },
            { emotion: "motivation", terms: ["давай сделаем", "готов работать", "вперёд", "вперед", "добьюсь", "получится", "let's do", "motivated"] },
            { emotion: "curiosity", terms: ["почему", "как это", "что если", "любопыт", "why", "how does", "what if", "curious"] },
            { emotion: "interest", terms: ["интересно", "расскажи", "подробнее", "объясни", "хочу узнать", "interesting", "tell me", "explain"] },
            { emotion: "happy", terms: ["рад", "рада", "счаст", "отлично", "прекрасно", "спасибо", "супер", "здорово", "happy", "great", "thanks"] }
        ]

        var detected = "neutral"
        for (var i = 0; i < rules.length; ++i) {
            var matched = false
            for (var j = 0; j < rules[i].terms.length; ++j) {
                if (text.indexOf(rules[i].terms[j]) !== -1) {
                    matched = true
                    break
                }
            }
            if (matched) {
                detected = rules[i].emotion
                break
            }
        }

        // Keep the current expression for neutral wording; avoid false emotional resets.
        if (detected === "neutral") return
        if (avatarController !== null && avatarController.setEmotion(detected))
            lastDetectedUserMood = detected
    }

    function pageTitle() {
        if (page === "diagnostics") return "Диагностика"
        if (page === "ecu") return "ECU / Прошивки"
        if (page === "knowledge") return "База знаний"
        if (page === "learning") return "Обучение ИИ"
        if (page === "backup") return "Резервные копии"
        if (page === "builds") return "Приложения и сборки"
        if (page === "memory") return "Память ассистента"
        if (page === "settings") return "Настройки"
        return "Обзор"
    }
    function styleIndex() { return ["realistic-3d", "stylized-3d", "2d", "minimal"].indexOf(profileController.avatarStyle) }
    function languageIndex() { return ["ru-RU", "en-US", "lv-LV", "de-DE"].indexOf(profileController.language) }
    function communicationIndex() { return ["technical", "concise", "detailed", "friendly"].indexOf(profileController.communicationStyle) }
    function voiceStyleIndex() { return ["calm", "neutral", "technical", "friendly"].indexOf(profileController.voiceStyle) }

    // Controller status is localized and may begin with upper- or lower-case text.
    // Treat common unavailable/error states as unhealthy instead of relying on a
    // case-sensitive substring check for only one Russian spelling.
    function componentStatusHealthy(status) {
        const normalized = String(status || "").trim().toLowerCase()
        if (normalized.length === 0) return false
        const failureMarkers = [
            "ошиб", "не удалось", "недоступ", "не найден", "не настроен",
            "не поддерживается", "отключ", "превышает допустимый",
            "некоррект", "слишком корот", "не распознана", "пустой"
        ]
        for (let i = 0; i < failureMarkers.length; ++i) {
            if (normalized.indexOf(failureMarkers[i]) >= 0) return false
        }
        return true
    }


component NavButton: Button {
    property string label: ""
    property string symbol: ""
    property bool selected: false
    Layout.fillWidth: true
    implicitHeight: 44
    flat: true
    highlighted: selected
    contentItem: RowLayout {
        spacing: 12
        Text { text: symbol; color: selected ? "#d8f4ff" : "#8fa0b4"; font.pixelSize: 18; Layout.leftMargin: 8 }
        Text { text: label; color: selected ? "#ffffff" : "#b7c4d2"; font.pixelSize: 13; font.weight: selected ? Font.DemiBold : Font.Normal; Layout.fillWidth: true; elide: Text.ElideRight }
    }
    background: Rectangle {
        radius: 9
        color: selected ? "#123e58" : (parent.hovered ? "#1b2b3a" : "transparent")
        border.color: selected ? "#168cff" : "transparent"
        border.width: selected ? 1.5 : 0
    }
}

component FieldLabel: Label {
    color: "#aab7c6"; font.pixelSize: 12; Layout.alignment: Qt.AlignVCenter
}

component AvatarChoice: Rectangle {
    id: choice
    property string gender: "female"
    property string label: ""
    property bool selected: false
    signal clicked()
    Layout.fillWidth: true
    Layout.preferredWidth: 170
    Layout.preferredHeight: 160
    implicitWidth: 170
    implicitHeight: 160
    radius: 12
    color: selected ? "#193d50" : "#202b39"
    border.width: selected ? 2 : 1
    border.color: selected ? "#39b8b0" : "#344458"
    ColumnLayout {
        anchors.centerIn: parent; spacing: 7
        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 66
            Layout.preferredHeight: 82
            AvatarPreview {
                anchors.fill: parent
                gender: choice.gender
                visible: choice.gender !== "female" ||
                    (profileController.avatarPortrait === "cyber"
                        ? portraitAnimated.status !== Image.Ready
                        : portraitPreview.status !== Image.Ready)
            }
            AnimatedImage {
                id: portraitAnimated
                anchors.fill: parent
                source: "qrc:/qt/qml/AutoMindAI/assistant_portrait_tech.gif"
                fillMode: Image.PreserveAspectCrop
                smooth: true
                playing: visible && !avatarController.reduceAnimationRate
                loops: AnimatedImage.Infinite
                visible: choice.gender === "female" && profileController.avatarPortrait === "cyber"
            }
            Image {
                id: portraitPreview
                anchors.fill: parent
                source: "qrc:/qt/qml/AutoMindAI/assistant_portrait.jpg"
                fillMode: Image.PreserveAspectCrop
                smooth: true
                visible: choice.gender === "female" && profileController.avatarPortrait === "classic" && status === Image.Ready
            }
        }
        Text { text: parent.parent.label; color: "#e8eef5"; font.pixelSize: 11; Layout.alignment: Qt.AlignHCenter }
        Text { text: parent.parent.selected ? "ВЫБРАН" : "ВЫБРАТЬ"; color: parent.parent.selected ? "#63d4c8" : "#8090a4"; font.pixelSize: 8; Layout.alignment: Qt.AlignHCenter }
    }
    MouseArea { anchors.fill: parent; onClicked: parent.clicked() }
}

component AvatarPreview: Item {
    property string gender: "female"
    implicitWidth: 66
    implicitHeight: 82

    Rectangle {
        anchors.fill: parent
        radius: width * 0.22
        color: "#24364d"
        border.color: "#405a79"
    }
    Rectangle {
        width: parent.width * 0.70
        height: parent.height * 0.40
        radius: width * 0.40
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.62
        color: gender === "male" ? "#526b88" : gender === "female" ? "#755b83" : "#5e7180"
    }
    Rectangle {
        width: parent.width * 0.46
        height: parent.height * 0.46
        radius: width / 2
        anchors.horizontalCenter: parent.horizontalCenter
        y: parent.height * 0.13
        color: gender === "male" ? "#c89e80" : gender === "female" ? "#d8ad92" : "#c6a58e"
        border.color: "#f0cbb0"
        Rectangle { width: parent.width * 0.13; height: parent.height * 0.07; radius: 3; color: "#344050"; x: parent.width * 0.22; y: parent.height * 0.43 }
        Rectangle { width: parent.width * 0.13; height: parent.height * 0.07; radius: 3; color: "#344050"; x: parent.width * 0.65; y: parent.height * 0.43 }
    }
}

component FeatureCard: Rectangle {
    id: card
    property string title: ""
    property string subtitle: ""
    property string status: ""
    property string targetPage: ""
    signal activated()
    Layout.fillWidth: true; Layout.preferredWidth: 240; Layout.preferredHeight: 140
    implicitWidth: 240; implicitHeight: 140
    radius: 14; color: hoverHandler.hovered ? "#1a2e45" : "#162333"; border.color: hoverHandler.hovered ? "#168cff" : "#2a4055"; border.width: 1
    ColumnLayout { anchors.fill: parent; anchors.margins: 18; spacing: 8
        Text { text: title; color: "#f0f4f9"; font.pixelSize: 15; font.bold: true }
        Text { text: subtitle; color: "#91a0b2"; font.pixelSize: 11; wrapMode: Text.WordWrap; Layout.fillWidth: true }
        Text { text: status; color: card.targetPage.length > 0 ? "#58bfff" : "#d3a65c"; font.pixelSize: 9; font.bold: true; wrapMode: Text.WordWrap; Layout.fillWidth: true }
    }
    HoverHandler { id: hoverHandler }
    TapHandler { enabled: card.targetPage.length > 0; onTapped: card.activated() }
}

component StatusRow: RowLayout {
    property string label: ""
    property string value: ""
    property bool ok: false
    Layout.fillWidth: true
    spacing: 7
    Rectangle {
        Layout.preferredWidth: 8
        Layout.preferredHeight: 8
        radius: 4
        color: ok ? AutoMindTheme.success : AutoMindTheme.warning
    }
    Text {
        text: label
        color: "#a9bad0"
        font.pixelSize: 11
        Layout.fillWidth: true
        elide: Text.ElideRight
    }
    Text {
        text: value
        color: ok ? "#dce8f4" : "#d9b477"
        font.pixelSize: 9
        elide: Text.ElideRight
        horizontalAlignment: Text.AlignRight
    }
}
}

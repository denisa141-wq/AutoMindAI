import QtQuick
import QtQuick3D
import QtQuick3D.AssetUtils

Item {
    id: root
    property string gender: "female"
    property string activity: "idle"
    property string emotion: "neutral"
    property real windStrength: 0.0
    property real lipSyncLevel: 0.0
    property real joy: 0.0
    property real sadness: 0.0
    property real surprise: 0.0
    property real empathy: 0.0
    property real interest: 0.0
    property real fatigue: 0.0
    property real motivation: 0.0
    property real curiosity: 0.0
    property real blinkAmount: 0.0
    property real gazeOffset: 0.0
    property real motionAmount: 1.0
    property url modelSource: ""
    property url riggedModelSource: ""
    property real eyeBlinkLeft: 0.0
    property real eyeBlinkRight: 0.0
    property real browDownLeft: 0.0
    property real browDownRight: 0.0
    property real browInnerUpLeft: 0.0
    property real browInnerUpRight: 0.0
    property real mouthSmileLeft: 0.0
    property real mouthSmileRight: 0.0
    property real mouthFrownLeft: 0.0
    property real mouthFrownRight: 0.0
    property real jawOpen: 0.0
    property real mouthPucker: 0.0
    // Schema v2 oral / eye / tongue
    property real tongueOut: 0.0
    property real tongueUp: 0.0
    property real tongueDown: 0.0
    property real tongueCurl: 0.0
    property real cheekPuffLeft: 0.0
    property real cheekPuffRight: 0.0
    property real pupilDilate: 0.5
    property real gazeYaw: 0.0
    property real gazePitch: 0.0
    property real modelScale: 112.0
    property real modelYOffset: -85.0

    readonly property color skinColor: gender === "male" ? "#c89e80" :
                                       gender === "female" ? "#d8ad92" : "#c6a58e"
    readonly property color hairColor: "#C2C7CF"
    readonly property color irisColor: "#8FAFC4"
    readonly property color eyebrowColor: "#777985"
    readonly property bool smiling: emotion === "smile" || emotion === "happy"
    readonly property bool sadExpression: emotion === "sad" || emotion === "crying"
    readonly property bool narrowedEyes: emotion === "happy" || emotion === "frown"
    readonly property bool modelLoaded: modelSource.toString().length > 0 && runtimeModel.status === RuntimeLoader.Success
    readonly property bool riggedModelLoaded: riggedModel.status === Loader3D.Ready
    // Raw RuntimeLoader GLB assets are display-only until a named morph adapter is available.
    readonly property bool facialControlsAvailable: riggedModelLoaded
    readonly property bool modelFailed: runtimeModel.status === RuntimeLoader.Error
    readonly property string modelLoadError: modelFailed ? runtimeModel.errorString : ""
    readonly property string modelLoadStatus: {
        if (root.modelSource.toString().length === 0) {
            if (root.riggedModelSource.toString().length === 0)
                return "Встроенная ригованная модель недоступна — используется макет"
            if (riggedModel.status === Loader3D.Loading)
                return "Загрузка встроенного ригованного аватара…"
            if (root.riggedModelLoaded)
                return "Встроенный ригованный аватар загружен; каналы лица подключены"
            if (riggedModel.status === Loader3D.Error)
                return "Ошибка загрузки встроенного аватара — используется макет"
            return "Подготовка встроенного 3D-аватара…"
        }
        if (runtimeModel.status === RuntimeLoader.Loading)
            return "Загрузка 3D-модели…"
        if (root.modelLoaded)
            return "GLB загружена; управление мимикой и языком пока не подключено"
        return "Не удалось загрузить модель — используется встроенный макет"
    }

    View3D {
        anchors.fill: parent
        camera: camera
        environment: SceneEnvironment {
            clearColor: "#172333"
            backgroundMode: SceneEnvironment.Color
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        PerspectiveCamera {
            id: camera
            position: Qt.vector3d(0, 0, 390)
            clipNear: 1
            clipFar: 2000
        }

        DirectionalLight {
            eulerRotation: Qt.vector3d(-18, -25, 0)
            brightness: 1.2
        }
        PointLight {
            position: Qt.vector3d(-180, 160, 260)
            brightness: 35
            quadraticFade: 0.002
        }

        Node {
            id: character
            position: Qt.vector3d(0, -30, 0)

            Node {
                id: importedCharacter
                visible: root.modelLoaded || root.riggedModelLoaded
                position: Qt.vector3d(0, root.modelYOffset, 0)
                scale: Qt.vector3d(root.modelScale, root.modelScale, root.modelScale)

                RuntimeLoader {
                    id: runtimeModel
                    source: root.modelSource
                    visible: root.modelLoaded
                }
                Loader3D {
                    id: riggedModel
                    active: root.modelSource.toString().length === 0 &&
                            root.riggedModelSource.toString().length > 0
                    source: active ? root.riggedModelSource : ""
                    asynchronous: true
                    visible: status === Loader3D.Ready
                }
                Binding { target: riggedModel.item; property: "eyeBlinkLeft"; value: root.eyeBlinkLeft; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "eyeBlinkRight"; value: root.eyeBlinkRight; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "browDownLeft"; value: root.browDownLeft; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "browDownRight"; value: root.browDownRight; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "browInnerUpLeft"; value: root.browInnerUpLeft; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "browInnerUpRight"; value: root.browInnerUpRight; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "mouthSmileLeft"; value: root.mouthSmileLeft; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "mouthSmileRight"; value: root.mouthSmileRight; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "mouthFrownLeft"; value: root.mouthFrownLeft; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "mouthFrownRight"; value: root.mouthFrownRight; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "jawOpen"; value: root.jawOpen; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "mouthPucker"; value: root.mouthPucker; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "cheekPuffLeft"; value: root.cheekPuffLeft; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "cheekPuffRight"; value: root.cheekPuffRight; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "tongueOut"; value: root.tongueOut; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "tongueUp"; value: root.tongueUp; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "tongueDown"; value: root.tongueDown; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "tongueCurl"; value: root.tongueCurl; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "pupilDilate"; value: root.pupilDilate; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "gazeYaw"; value: root.gazeYaw; when: riggedModel.status === Loader3D.Ready }
                Binding { target: riggedModel.item; property: "gazePitch"; value: root.gazePitch; when: riggedModel.status === Loader3D.Ready }
            }

            Node {
                id: proceduralFallback
                visible: !root.modelLoaded && !root.riggedModelLoaded

                Model {
                    source: "#Cylinder"
                    position: Qt.vector3d(0, -105, 0)
                    scale: Qt.vector3d(1.05, 1.35, 0.58)
                    materials: PrincipledMaterial {
                        baseColor: root.gender === "male" ? "#202A36" :
                                   root.gender === "female" ? "#151C27" : "#1B2633"
                        roughness: 0.82
                    }
                }

                // Long hair is split into independently animated locks.
                Node {
                    id: hairRoot
                    position: Qt.vector3d(0, 12, -28)

                    Model {
                        source: "#Sphere"
                        position: Qt.vector3d(0, 54, -4)
                        scale: Qt.vector3d(0.82, 0.92, 0.48)
                        materials: PrincipledMaterial { baseColor: root.hairColor; roughness: 0.48 }
                    }
                    Node {
                        id: leftHair
                        position: Qt.vector3d(-52, 4, 0)
                        Model {
                            source: "#Cylinder"
                            position: Qt.vector3d(0, -42, 0)
                            scale: Qt.vector3d(0.23, 1.55, 0.28)
                            materials: PrincipledMaterial { baseColor: root.hairColor; roughness: 0.48 }
                        }
                    }
                    Node {
                        id: rightHair
                        position: Qt.vector3d(52, 4, 0)
                        Model {
                            source: "#Cylinder"
                            position: Qt.vector3d(0, -42, 0)
                            scale: Qt.vector3d(0.23, 1.55, 0.28)
                            materials: PrincipledMaterial { baseColor: root.hairColor; roughness: 0.48 }
                        }
                    }
                    Node {
                        id: frontHair
                        position: Qt.vector3d(0, 76, 35)
                        Model {
                            source: "#Sphere"
                            position: Qt.vector3d(0, 0, 0)
                            scale: Qt.vector3d(0.45, 0.24, 0.15)
                            materials: PrincipledMaterial { baseColor: root.hairColor; roughness: 0.48 }
                        }
                    }
                }

                Model {
                    source: "#Sphere"
                    position: Qt.vector3d(0, 42, 0)
                    scale: Qt.vector3d(0.78, 0.94, 0.72)
                    materials: PrincipledMaterial { baseColor: root.skinColor; roughness: 0.72 }
                }

                // Layered eyes: sclera + iris + pupil (proxy quality)
                Repeater3D {
                    model: [-1, 1]
                    delegate: Node {
                        // Sclera
                        Model {
                            source: "#Sphere"
                            position: Qt.vector3d(modelData * 29, 47, 60)
                            scale: Qt.vector3d(
                                0.15,
                                (root.surprise > 0.5 || root.curiosity > 0.5 ? 0.09 :
                                 root.narrowedEyes || root.fatigue > 0.5 ? 0.045 : 0.075)
                                * (1.0 - Math.max(root.blinkAmount, root.eyeBlinkLeft, root.eyeBlinkRight)) + 0.004,
                                0.035)
                            materials: PrincipledMaterial { baseColor: "#f2f1ec"; roughness: 0.35 }
                        }
                        // Iris (canonical warm brown)
                        Model {
                            source: "#Sphere"
                            position: Qt.vector3d(
                                modelData * 29 + root.gazeYaw * 6 + root.gazeOffset,
                                47 + root.gazePitch * 4,
                                64)
                            visible: Math.max(root.blinkAmount, root.eyeBlinkLeft, root.eyeBlinkRight) < 0.82
                            scale: Qt.vector3d(
                                0.055 * (0.85 + root.pupilDilate * 0.15),
                                root.narrowedEyes ? 0.032 : 0.055,
                                0.022)
                            materials: PrincipledMaterial {
                                baseColor: root.irisColor   // warm brown iris
                                roughness: 0.22
                            }
                        }
                        // Pupil
                        Model {
                            source: "#Sphere"
                            position: Qt.vector3d(
                                modelData * 29 + root.gazeYaw * 6 + root.gazeOffset,
                                47 + root.gazePitch * 4,
                                66)
                            visible: Math.max(root.blinkAmount, root.eyeBlinkLeft, root.eyeBlinkRight) < 0.82
                            scale: Qt.vector3d(
                                0.018 * (0.55 + root.pupilDilate * 0.9),
                                root.narrowedEyes ? 0.012 : 0.018 * (0.55 + root.pupilDilate * 0.9),
                                0.012)
                            materials: PrincipledMaterial { baseColor: "#0a0a0c"; roughness: 0.6 }
                        }
                    }
                }

                // Eyebrows change angle with the selected emotion.
                Model {
                    source: "#Cylinder"
                    position: Qt.vector3d(-29, 63, 61)
                    eulerRotation.z: root.emotion === "frown" ? -18 :
                                     root.surprise > 0.5 || root.curiosity > 0.5 ? 16 :
                                     root.sadExpression ? 15 : root.smiling ? 5 : 0
                    scale: Qt.vector3d(0.22, 0.025, 0.025)
                    materials: PrincipledMaterial { baseColor: root.eyebrowColor; roughness: 0.8 }
                }
                Model {
                    source: "#Cylinder"
                    position: Qt.vector3d(29, 63, 61)
                    eulerRotation.z: root.emotion === "frown" ? 18 :
                                     root.surprise > 0.5 || root.curiosity > 0.5 ? -16 :
                                     root.sadExpression ? -15 : root.smiling ? -5 : 0
                    scale: Qt.vector3d(0.22, 0.025, 0.025)
                    materials: PrincipledMaterial { baseColor: root.eyebrowColor; roughness: 0.8 }
                }

                    // Oral cavity: proxy geometry only; production asset uses a skinned face mesh.
                    Node {
                        id: mouthNode
                        property real openAmount: Math.max(root.jawOpen, Math.min(1.0, root.lipSyncLevel))
                        property real smile: Math.max(root.mouthSmileLeft, root.mouthSmileRight)
                        property real frown: Math.max(root.mouthFrownLeft, root.mouthFrownRight)

                        // Dark oral cavity gives depth behind the teeth.
                        Model {
                            source: "#Sphere"
                            position: Qt.vector3d(0, 16 - mouthNode.openAmount * 5, 68)
                            scale: Qt.vector3d(0.145, 0.018 + mouthNode.openAmount * 0.105, 0.018)
                            materials: PrincipledMaterial { baseColor: "#321b22"; roughness: 0.9 }
                        }

                        // Upper lip.
                        Model {
                            source: "#Sphere"
                            position: Qt.vector3d(0, 17 - mouthNode.openAmount * 5, 70)
                            scale: Qt.vector3d(0.17 + mouthNode.smile * 0.035 - mouthNode.frown * 0.025,
                                               0.028 + mouthNode.openAmount * 0.12, 0.035)
                            materials: PrincipledMaterial { baseColor: "#a05a64"; roughness: 0.42 }
                        }

                        // Eight individually modelled upper incisors/canines in a compact proxy arc.
                        Repeater3D {
                            model: [-3.5, -2.5, -1.5, -0.5, 0.5, 1.5, 2.5, 3.5]
                            delegate: Model {
                                source: "#Cube"
                                visible: mouthNode.openAmount > 0.08
                                position: Qt.vector3d(modelData * 0.018,
                                                     19 - mouthNode.openAmount * 2,
                                                     72 - Math.abs(modelData) * 0.0008)
                                scale: Qt.vector3d(0.015, 0.026 + mouthNode.openAmount * 0.008, 0.018)
                                materials: PrincipledMaterial { baseColor: "#e8e4d9"; roughness: 0.24 }
                            }
                        }

                        // Lower teeth move down with jaw opening.
                        Repeater3D {
                            model: [-3.5, -2.5, -1.5, -0.5, 0.5, 1.5, 2.5, 3.5]
                            delegate: Model {
                                source: "#Cube"
                                visible: mouthNode.openAmount > 0.08
                                position: Qt.vector3d(modelData * 0.017,
                                                     13 - mouthNode.openAmount * 10,
                                                     71 - Math.abs(modelData) * 0.0008)
                                scale: Qt.vector3d(0.014, 0.022, 0.017)
                                materials: PrincipledMaterial { baseColor: "#e0dcd0"; roughness: 0.27 }
                            }
                        }

                        // Upper/lower gum lines.
                        Model {
                            source: "#Sphere"
                            visible: mouthNode.openAmount > 0.15
                            position: Qt.vector3d(0, 20.5 - mouthNode.openAmount * 1.5, 70)
                            scale: Qt.vector3d(0.13, 0.012, 0.014)
                            materials: PrincipledMaterial { baseColor: "#c47a7a"; roughness: 0.55 }
                        }
                        Model {
                            source: "#Sphere"
                            visible: mouthNode.openAmount > 0.15
                            position: Qt.vector3d(0, 11 - mouthNode.openAmount * 8, 69)
                            scale: Qt.vector3d(0.12, 0.01, 0.012)
                            materials: PrincipledMaterial { baseColor: "#b86f75"; roughness: 0.58 }
                        }

                        // Tongue body and tip are separate volumes so the proxy reads as a tongue,
                        // while the production rig uses tongueOut/Up/Down/Curl morph targets.
                        Model {
                            source: "#Sphere"
                            visible: mouthNode.openAmount > 0.12 || root.tongueOut > 0.05
                            position: Qt.vector3d(0,
                                14 - mouthNode.openAmount * 7 + root.tongueUp * 4 - root.tongueDown * 3,
                                69 + root.tongueOut * 12)
                            scale: Qt.vector3d(0.064 + root.tongueCurl * 0.014,
                                               0.027 + root.tongueOut * 0.018,
                                               0.052 + root.tongueOut * 0.07)
                            materials: PrincipledMaterial { baseColor: "#c97b84"; roughness: 0.34 }
                        }
                        Model {
                            source: "#Sphere"
                            visible: mouthNode.openAmount > 0.16 || root.tongueOut > 0.05
                            position: Qt.vector3d(0,
                                13 - mouthNode.openAmount * 6 + root.tongueUp * 5 - root.tongueDown * 4,
                                73 + root.tongueOut * 19)
                            scale: Qt.vector3d(0.038 + root.tongueCurl * 0.01,
                                               0.018,
                                               0.032 + root.tongueOut * 0.04)
                            materials: PrincipledMaterial { baseColor: "#d68b92"; roughness: 0.32 }
                        }
                    }

                // Tears appear only for the crying expression.
                Repeater3D {
                    model: [-1, 1]
                    delegate: Model {
                        source: "#Sphere"
                        visible: root.emotion === "crying"
                        position: Qt.vector3d(modelData * 30, 30, 67)
                        scale: Qt.vector3d(0.025, 0.07, 0.018)
                        materials: PrincipledMaterial {
                            baseColor: "#79c9ee"
                            roughness: 0.12
                            opacity: 0.82
                        }
                    }
                }
            }
        }

        SequentialAnimation {
            running: proceduralFallback.visible
            loops: Animation.Infinite
            PauseAnimation { duration: 1800 }
            NumberAnimation { target: root; property: "blinkAmount"; to: 1.0; duration: 85; easing.type: Easing.OutQuad }
            PauseAnimation { duration: 65 }
            NumberAnimation { target: root; property: "blinkAmount"; to: 0.0; duration: 130; easing.type: Easing.OutCubic }
            PauseAnimation { duration: 2400 }
            NumberAnimation { target: root; property: "blinkAmount"; to: 1.0; duration: 75; easing.type: Easing.OutQuad }
            PauseAnimation { duration: 55 }
            NumberAnimation { target: root; property: "blinkAmount"; to: 0.0; duration: 125; easing.type: Easing.OutCubic }
        }
        SequentialAnimation {
            running: proceduralFallback.visible
            loops: Animation.Infinite
            NumberAnimation { target: root; property: "gazeOffset"; to: 2.5; duration: 900; easing.type: Easing.InOutSine }
            PauseAnimation { duration: 500 }
            NumberAnimation { target: root; property: "gazeOffset"; to: -2.5; duration: 1200; easing.type: Easing.InOutSine }
            PauseAnimation { duration: 650 }
            NumberAnimation { target: root; property: "gazeOffset"; to: 0.0; duration: 700; easing.type: Easing.InOutSine }
        }

        NumberAnimation {
            target: character
            property: "eulerRotation.x"
            from: -0.8
            to: 0.8
            duration: root.activity === "thinking" ? 2600 : 4200
            loops: Animation.Infinite
            easing.type: Easing.InOutSine
            running: root.motionAmount > 0
        }
        NumberAnimation {
            target: character
            property: "eulerRotation.y"
            from: -2
            to: 2
            duration: 3600
            loops: Animation.Infinite
            easing.type: Easing.InOutSine
            running: root.motionAmount > 0
        }
        NumberAnimation {
            target: leftHair
            property: "eulerRotation.z"
            from: -root.windStrength * 12
            to: root.windStrength * 12
            duration: 850
            loops: Animation.Infinite
            easing.type: Easing.InOutSine
            running: root.windStrength > 0.01 && proceduralFallback.visible
        }
        NumberAnimation {
            target: rightHair
            property: "eulerRotation.z"
            from: root.windStrength * 12
            to: -root.windStrength * 12
            duration: 1030
            loops: Animation.Infinite
            easing.type: Easing.InOutSine
            running: root.windStrength > 0.01 && proceduralFallback.visible
        }
        NumberAnimation {
            target: frontHair
            property: "eulerRotation.z"
            from: -root.windStrength * 7
            to: root.windStrength * 7
            duration: 720
            loops: Animation.Infinite
            easing.type: Easing.InOutSine
            running: root.windStrength > 0.01 && proceduralFallback.visible
        }
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        radius: 6
        color: "#d91b2633"
        border.color: root.modelFailed ? "#b85b5b" : "#52677e"
        visible: root.modelSource.toString().length > 0 &&
                 (runtimeModel.status === RuntimeLoader.Loading || root.modelFailed)
        height: messageText.implicitHeight + 14
        Text {
            id: messageText
            anchors.fill: parent
            anchors.margins: 7
            color: "#f0d7d7"
            font.pixelSize: 10
            wrapMode: Text.Wrap
            text: runtimeModel.status === RuntimeLoader.Loading
                  ? "Загрузка 3D-модели…"
                  : "Ошибка загрузки 3D-модели: " + root.modelLoadError
        }
    }
}
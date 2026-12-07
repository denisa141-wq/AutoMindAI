import QtQuick
import QtQuick3D
import QtQuick3D.AssetUtils

Item {
    id: root
    property string gender: "female"
    property string activity: "idle"
    property real motionAmount: 1.0
    property url modelSource: ""
    property real modelScale: 100.0
    property real modelYOffset: -85.0
    readonly property string modelLoadStatus: {
        if (root.modelSource.toString().length === 0)
            return "Модель не выбрана — используется встроенный макет"
        if (runtimeModel.status === RuntimeLoader.Loading)
            return "Загрузка 3D-модели…"
        if (runtimeModel.status === RuntimeLoader.Success)
            return "3D-модель загружена"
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
            position: Qt.vector3d(0, 0, 520)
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
                visible: runtimeModel.status === RuntimeLoader.Success
                position: Qt.vector3d(0, root.modelYOffset, 0)
                scale: Qt.vector3d(root.modelScale, root.modelScale, root.modelScale)

                RuntimeLoader {
                    id: runtimeModel
                    source: root.modelSource
                }
            }

            Node {
                id: proceduralFallback
                visible: runtimeModel.status !== RuntimeLoader.Success

            Model {
                source: "#Cylinder"
                position: Qt.vector3d(0, -105, 0)
                scale: Qt.vector3d(1.05, 1.35, 0.58)
                materials: PrincipledMaterial {
                    baseColor: root.gender === "male" ? "#526b88" :
                               root.gender === "female" ? "#879dbb" : "#718b9b"
                    roughness: 0.82
                }
            }

            Model {
                source: "#Sphere"
                position: Qt.vector3d(0, 42, 0)
                scale: Qt.vector3d(0.78, 0.94, 0.72)
                materials: PrincipledMaterial {
                    baseColor: root.gender === "male" ? "#c89e80" :
                               root.gender === "female" ? "#d8ad92" : "#c6a58e"
                    roughness: 0.72
                }
            }

            Model {
                source: "#Sphere"
                position: Qt.vector3d(0, 83, -13)
                scale: Qt.vector3d(0.84, 0.88, 0.42)
                materials: PrincipledMaterial {
                    baseColor: root.gender === "female" ? "#d9dce4" : "#303b49"
                    roughness: 0.9
                }
                visible: root.gender === "female"
            }

            Model {
                source: "#Sphere"
                position: Qt.vector3d(-29, 47, 60)
                scale: Qt.vector3d(0.11, 0.055, 0.035)
                materials: PrincipledMaterial { baseColor: "#263c55"; roughness: 0.4 }
            }
            Model {
                source: "#Sphere"
                position: Qt.vector3d(29, 47, 60)
                scale: Qt.vector3d(0.11, 0.055, 0.035)
                materials: PrincipledMaterial { baseColor: "#263c55"; roughness: 0.4 }
            }
            }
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
    }
}

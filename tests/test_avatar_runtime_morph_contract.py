#!/usr/bin/env python3
"""Static checks for the normalized avatar channel contract and truthful asset status."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "src/avatar/avatar_controller.hpp"
ADAPTER_CPP = ROOT / "src/avatar/glb_morph_adapter.cpp"
MANIFEST = ROOT / "assets/avatar_rig_manifest.json"
BRIDGE = ROOT / "src/gui/avatar_presentation_bridge.hpp"
BRIDGE_CPP = ROOT / "src/gui/avatar_presentation_bridge.cpp"
QML = ROOT / "qml/Avatar3D.qml"
MAIN_QML = ROOT / "qml/Main.qml"
CONTRACT = ROOT / "docs/AVATAR_RUNTIME_MORPH_CONTRACT.md"
UNREAL_EMOTION_COMPONENT = (
    ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/"
    "EmotionAvatarComponent.cpp"
)

CHANNELS = {
    "eye_blink_left": "eyeBlinkLeft",
    "eye_blink_right": "eyeBlinkRight",
    "brow_down_left": "browDownLeft",
    "brow_down_right": "browDownRight",
    "brow_inner_up_left": "browInnerUpLeft",
    "brow_inner_up_right": "browInnerUpRight",
    "mouth_smile_left": "mouthSmileLeft",
    "mouth_smile_right": "mouthSmileRight",
    "mouth_frown_left": "mouthFrownLeft",
    "mouth_frown_right": "mouthFrownRight",
    "jaw_open": "jawOpen",
    "mouth_pucker": "mouthPucker",
    "tongue_out": "tongueOut",
    "tongue_up": "tongueUp",
    "tongue_down": "tongueDown",
    "tongue_curl": "tongueCurl",
    "cheek_puff_left": "cheekPuffLeft",
    "cheek_puff_right": "cheekPuffRight",
}


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def main() -> int:
    header = HEADER.read_text(encoding="utf-8")
    adapter_cpp = ADAPTER_CPP.read_text(encoding="utf-8")
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    bridge = BRIDGE.read_text(encoding="utf-8")
    bridge_cpp = BRIDGE_CPP.read_text(encoding="utf-8")
    qml = QML.read_text(encoding="utf-8")
    main_qml = MAIN_QML.read_text(encoding="utf-8")
    contract = CONTRACT.read_text(encoding="utf-8")
    unreal_emotion = UNREAL_EMOTION_COMPONENT.read_text(encoding="utf-8")

    for native, qml_name in CHANNELS.items():
        require(native in header, f"Native controller is missing {native}")
        require(qml_name in adapter_cpp, f"GLB adapter is missing required target {qml_name}")
        require(qml_name in bridge, f"Qt bridge is missing {qml_name}")
        require(f'property real {qml_name}:' in qml,
                f"Avatar3D.qml is missing normalized channel {qml_name}")
        require(f'property: "{qml_name}"' in qml,
                f"Rigged QML adapter does not bind {qml_name}")
        require(native in contract and qml_name in contract,
                f"Contract table is missing {native} -> {qml_name}")

    required_targets = manifest.get("required_morph_targets", [])
    require(len(required_targets) == 18, "Rig manifest must declare exactly 18 required morph targets")
    require(set(required_targets) == set(CHANNELS.values()),
            "Rig manifest and normalized runtime channel table must describe the same 18 targets")
    require("cheek_puff_left" in adapter_cpp and "cheek_puff_right" in adapter_cpp,
            "GLB adapter must map both cheek-puff state fields")

    require("float AvatarPresentationBridge::cheekPuffLeft()" in bridge_cpp and
            "float AvatarPresentationBridge::cheekPuffRight()" in bridge_cpp,
            "Qt bridge must publish both cheek-puff values")
    require("bool AvatarPresentationBridge::setCheekPuff(float left, float right)" in bridge_cpp,
            "Qt bridge must expose the bounded cheek-puff setter")
    require("avatarController.cheekPuffLeft" in main_qml and
            "avatarController.cheekPuffRight" in main_qml,
            "Main.qml must forward both cheek-puff channels to the avatar instances")
    dock_loader = main_qml.split("id: dockAvatarLoader", 1)[1].split(
        'source: active ? "Avatar3D.qml" : ""', 1
    )[0]
    require('avatarController.avatarMode === "ThreeDimensional"' in dock_loader,
            "The compact avatar view must honor the hardware-selected 2D/3D mode and must not bypass the resource governor.")

    require("facialControlsAvailable: riggedModelLoaded" in qml,
            "Raw GLB must not be reported as facially controllable without an adapter")
    require("управление мимикой и языком пока не подключено" in qml,
            "Raw GLB status must disclose that live facial control is not connected")
    require("Raw GLB loaded by RuntimeLoader: currently display-only" in contract,
            "Contract must document the RuntimeLoader capability boundary")

    require('SemanticToMorphs.Add(TEXT("fatigue")' not in unreal_emotion,
            "Fatigue must not be mapped to persistent eye-blink morphs")

    require("return eyeGazeController_.state().blink_left;" in bridge_cpp,
            "Qt avatar bridge must publish the dedicated controller's left blink output")
    require("return eyeGazeController_.state().blink_right;" in bridge_cpp,
            "Qt avatar bridge must publish the dedicated controller's right blink output")
    require("eyeGazeController_.update(eyeTarget_, deltaSeconds)" in bridge_cpp,
            "Qt bridge must keep the eye controller updated")

    face_driver_header = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/FaceCurveDriverComponent.h").read_text(encoding="utf-8")
    face_driver_cpp = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/FaceCurveDriverComponent.cpp").read_text(encoding="utf-8")
    face_driver_readme = (ROOT / "Unreal/AutoMindAICompanion/FaceCurveDriverComponent-README.md").read_text(encoding="utf-8")
    require("TArray<FString> GetConfigurationWarnings() const;" in face_driver_header,
            "MetaHuman face driver must expose configuration diagnostics to Blueprint")
    require("ValidChannels.Contains(Mapping.EmotionChannel)" in face_driver_cpp,
            "Face driver must detect unsupported emotion channels")
    require("FMath::IsFinite(Mapping.Weight)" in face_driver_cpp,
            "Face driver must detect non-finite or out-of-range mapping weights")
    require("SeenEmotionMappings.Contains(Key)" in face_driver_cpp,
            "Face driver must detect duplicate emotion mapping pairs")
    require("SeenSpeechTargets.Find(Target.Value)" in face_driver_cpp,
            "Face driver must detect speech channels sharing the same curve")
    require("Morph-target output is enabled, but the configured face mesh was not found." in face_driver_cpp,
            "Morph-target mode must report a missing face mesh")
    require("These checks validate the component configuration only." in face_driver_readme,
            "Documentation must distinguish config checks from actual rig-asset validation")
    require("TArray<FString> GetCurveInventoryWarnings(const TArray<FName>& AvailableCurveNames) const;" in face_driver_header,
            "MetaHuman face driver must expose rig curve inventory validation")
    require("AvailableCurves.Contains(CurveName)" in face_driver_cpp,
            "Rig validation must detect configured curves missing from the supplied inventory")
    require("No curve inventory was supplied; the selected rig cannot be validated." in face_driver_cpp,
            "An empty rig inventory must not be reported as a successful validation")
    require("GetCurveInventoryWarnings(AvailableCurveNames)" in face_driver_readme,
            "Documentation must explain how to validate the selected rig inventory")

    print("Avatar runtime morph contract checks passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

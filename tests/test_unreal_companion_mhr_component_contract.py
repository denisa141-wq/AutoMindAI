from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion"


def test_companion_test_avatar_installs_existing_mhr_runtime_component():
    header = (PLUGIN / "Public/CompanionTestAvatar.h").read_text(encoding="utf-8")
    source = (PLUGIN / "Private/CompanionTestAvatar.cpp").read_text(encoding="utf-8")
    runtime_header = (PLUGIN / "Public/MhrExpressionRuntimeComponent.h").read_text(
        encoding="utf-8"
    )

    assert '#include "MhrExpressionRuntimeComponent.h"' in source
    assert "TObjectPtr<class UMhrExpressionRuntimeComponent> MhrExpressionRuntime;" in header
    assert "UMhrExpressionRuntimeComponent : public UActorComponent" in runtime_header
    assert "MhrExpressionRuntime = CreateDefaultSubobject<UMhrExpressionRuntimeComponent>" in source
    assert "MhrExpressionRuntime->InputProvider = EMhrExpressionInput::CompanionMhr72;" in source
    assert "MhrExpressionRuntime->OutputMode = EMhrExpressionOutput::MhrNativeShapeKeys;" in source
    assert "MhrExpressionRuntime->AvatarFaceComponent = FaceAnimation;" in source
    assert source.index("FaceAnimation = CreateDefaultSubobject") < source.index(
        "MhrExpressionRuntime = CreateDefaultSubobject"
    )


def test_ue5_face_mesh_remains_blueprint_assignable_for_reviewed_mhr_rig():
    source = (PLUGIN / "Private/CompanionTestAvatar.cpp").read_text(encoding="utf-8")
    header = (PLUGIN / "Public/CompanionTestAvatar.h").read_text(encoding="utf-8")
    assert "Optional skeletal face rig: assign the project's approved avatar mesh in a Blueprint." in source
    assert "FaceAnimation->FaceMesh = FaceMesh;" in source
    assert "TObjectPtr<class USkeletalMeshComponent> FaceMesh;" in header

from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion"
FACE_CPP = PLUGIN / "Private/AvatarFaceAnimationComponent.cpp"
RUNTIME_CPP = PLUGIN / "Private/MhrExpressionRuntimeComponent.cpp"
TEST_AVATAR_CPP = PLUGIN / "Private/CompanionTestAvatar.cpp"

def test_face_animation_rejects_an_empty_skeletal_mesh_component():
    source = FACE_CPP.read_text(encoding="utf-8")
    assert "if (!FaceMesh || !FaceMesh->GetSkeletalMeshAsset())" in source
    assert "FaceMesh->GetSkeletalMeshAsset() ||" in source
    assert "native expression input rejected because FaceMesh has no SkeletalMesh asset assigned" in source

def test_mhr_runtime_validates_the_asset_not_only_component_pointer():
    source = RUNTIME_CPP.read_text(encoding="utf-8")
    assert source.count("FaceMesh->GetSkeletalMeshAsset()") >= 4
    assert "Native MHR output requires an imported SkeletalMesh asset assigned to FaceMesh" in source
    assert "Native MHR output requires an imported SkeletalMesh asset assigned to FaceMesh" in source
    assert "Native MHR shape-key output requires a supported MHR 72 or Audio2Face input provider" in source

def test_companion_avatar_keeps_the_native_mhr_writer_connection():
    source = TEST_AVATAR_CPP.read_text(encoding="utf-8")
    assert "MhrExpressionRuntime = CreateDefaultSubobject<UMhrExpressionRuntimeComponent>" in source
    assert "MhrExpressionRuntime->AvatarFaceComponent = FaceAnimation;" in source

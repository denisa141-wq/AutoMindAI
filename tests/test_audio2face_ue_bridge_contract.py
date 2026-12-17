from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/MhrExpressionRuntimeComponent.h"
SOURCE = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/MhrExpressionRuntimeComponent.cpp"
AVATAR_HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/AvatarFaceAnimationComponent.h"
AVATAR_SOURCE = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/AvatarFaceAnimationComponent.cpp"
A2F_MHR_MAP = ROOT / "assets/a2f_arkit_to_mhr_v1.json"
MHR_FACE_CATALOG = ROOT / "assets/mhr_face_expression_catalog_v1.json"
MHR_IMPORTER = ROOT / "tools/import_mhr_lods_into_unreal.py"


def test_audio2face_is_an_explicit_opt_in_provider_and_keeps_mhr_default():
    header = HEADER.read_text(encoding="utf-8")
    assert "CompanionMhr72" in header
    assert "NvidiaAudio2FaceArkit52" in header
    assert "InputProvider = EMhrExpressionInput::CompanionMhr72" in header
    assert "Audio2FaceToMetaHumanCurveNames" in header


def test_audio2face_frames_use_existing_single_face_curve_writer():
    source = SOURCE.read_text(encoding="utf-8")
    assert "FaceCurveDriver->SetExternalFaceCurves(Curves)" in source
    assert "InputProvider != EMhrExpressionInput::NvidiaAudio2FaceArkit52" in source
    assert "FaceCurveDriver->bApplyAsMorphTargets" in source
    assert "if (bAudio2FaceStreamActive) return;" in source


def test_audio2face_frames_reject_stale_invalid_and_unmapped_data():
    source = SOURCE.read_text(encoding="utf-8")
    assert "TimestampMicroseconds <= LastAudio2FaceTimestampMicroseconds" in source
    assert "!FMath::IsFinite(*Weight)" in source
    assert "*Weight < 0.0f || *Weight > 1.0f" in source
    assert "Curves.IsEmpty()" in source
    assert "No explicit Audio2Face ARKit-to-MetaHuman curve mapping is configured." in source


def test_audio2face_targets_are_checked_against_the_real_rig_inventory():
    source = SOURCE.read_text(encoding="utf-8")
    assert "Audio2Face targets remain unverified." in source
    assert "Audio2Face target curve '%s' is absent from the supplied rig inventory." in source
    assert "Multiple Audio2Face sources target MetaHuman curve '%s'." in source


def test_audio2face_rejects_partial_frames_instead_of_clearing_missing_curves():
    source = SOURCE.read_text(encoding="utf-8")
    assert "Require a complete configured frame" in source
    assert "if (!Weight)" in source


def test_audio2face_stream_timeout_releases_face_and_restores_host_fallback():
    header = HEADER.read_text(encoding="utf-8")
    source = SOURCE.read_text(encoding="utf-8")
    assert "Audio2FaceFrameTimeoutSeconds = 0.5f" in header
    assert "bAudio2FaceStreamActive" in header
    assert "TickComponent" in header
    assert "GetWorld()->GetTimeSeconds() - LastAudio2FaceFrameSeconds > Timeout" in source
    assert "frame stream timed out" in source
    assert "bAudio2FaceStreamActive = false" in source
    assert "if (bAudio2FaceStreamActive) return;" in source
    assert "if (bAudio2FaceStreamActive)" in source


def test_native_mhr_face_catalog_maps_all_72_coefficients_to_shape_45_through_116():
    import json
    catalog = json.loads(MHR_FACE_CATALOG.read_text(encoding="utf-8"))
    channels = catalog["channels"]
    assert catalog["coefficient_count"] == 72
    assert catalog["coefficient_range"] == [-1, 1]
    assert len(channels) == 72
    assert [row["coefficient_index"] for row in channels] == list(range(72))
    assert [row["shape_key"] for row in channels] == [f"shape_{i}" for i in range(45, 117)]
    assert all(row["shape_key_index"] == 45 + row["coefficient_index"] for row in channels)


def test_audio2face_native_mhr_mapping_matches_versioned_json():
    import json
    mapping = json.loads(A2F_MHR_MAP.read_text(encoding="utf-8"))
    source = SOURCE.read_text(encoding="utf-8")
    assert len(mapping["channels"]) == 44
    for row in mapping["channels"]:
        indices = row["mhr_coefficient_indices"]
        padded = indices + [-1] * (4 - len(indices))
        expected = f'{{TEXT("{row["arkit_channel"]}"), {len(indices)}, {{{", ".join(map(str, padded))}}}}}'
        assert expected in source, row["arkit_channel"]


def test_native_mhr_output_preserves_signed_coefficients_and_single_writer():
    header = HEADER.read_text(encoding="utf-8")
    source = SOURCE.read_text(encoding="utf-8")
    avatar_header = AVATAR_HEADER.read_text(encoding="utf-8")
    avatar_source = AVATAR_SOURCE.read_text(encoding="utf-8")
    assert "MhrNativeShapeKeys" in header
    assert header.index("MetaHumanFaceCurves") < header.index("MhrNativeShapeKeys")
    assert "OutputMode = EMhrExpressionOutput::AvatarMorphTargets" in header
    assert "SetExternalMhrExpressionCoefficients" in avatar_header
    assert "ClearExternalMhrExpressionCoefficients" in avatar_header
    assert "SafeSignedWeight" in source
    assert "Number < -1.0 || Number > 1.0" in source
    assert "Coefficients.Add(static_cast<float>(Number))" in source
    assert "45 + Index" in avatar_source
    assert "SafeSigned(Current)" in avatar_source
    assert "FaceMesh->SetMorphTarget(MhrExpressionShapeKeyNames[Index]" in avatar_source


def test_native_mhr_importer_checks_exact_shape_key_inventory():
    importer = MHR_IMPORTER.read_text(encoding="utf-8")
    assert 'EXPECTED_MORPH_TARGET_NAMES = [f"shape_{index}" for index in range(117)]' in importer
    assert 'EXPECTED_MHR_FACE_EXPRESSION_SHAPES = [f"shape_{index}" for index in range(45, 117)]' in importer
    assert "morph_name_set != expected_morph_name_set" in importer
    assert '"mhr_face_expression_shape_keys"' in importer


def test_audio2face_native_mode_requires_real_mhr_face_mesh_and_uses_timeout():
    header = HEADER.read_text(encoding="utf-8")
    source = SOURCE.read_text(encoding="utf-8")
    assert "MhrNativeShapeKeys" in source
    assert "AvatarFaceComponent->SetExternalMhrExpressionCoefficients(Coefficients)" in source
    assert "Audio2FaceFrameTimeoutSeconds" in header
    assert "frame stream timed out" in source
    assert "AvatarFaceComponent->ClearExternalMhrExpressionCoefficients()" in source

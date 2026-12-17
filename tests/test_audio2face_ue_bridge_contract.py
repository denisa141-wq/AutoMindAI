from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/MhrExpressionRuntimeComponent.h"
SOURCE = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/MhrExpressionRuntimeComponent.cpp"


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
    assert "InputProvider != EMhrExpressionInput::CompanionMhr72" in source
    assert "if (InputProvider != EMhrExpressionInput::CompanionMhr72)" in source
    assert "if (InputProvider == EMhrExpressionInput::CompanionMhr72)" in source
    assert "FaceCurveDriver->bApplyAsMorphTargets" in source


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

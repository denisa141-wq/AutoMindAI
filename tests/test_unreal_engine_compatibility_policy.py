import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "Unreal" / "AutoMindAICompanion"
POLICY = PLUGIN / "unreal-engine-compatibility.json"
HEADER = PLUGIN / "Source" / "AutoMindAICompanion" / "Public" / "AutoMindAIEngineCompatibility.h"
BUILD_SCRIPT = PLUGIN / "Build-UE.ps1"


def test_policy_declares_ue5_family_and_excludes_unverified_major_versions():
    policy = json.loads(POLICY.read_text(encoding="utf-8"))
    assert policy["supported_major_versions"] == [5]
    assert policy["minimum_version"] == "5.0"
    assert policy["maximum_target_version"] == "5.9"
    assert policy["latest_released_version"] == "5.9.0"
    assert policy["latest_released_date"] == "2026-12-10"
    assert policy["future_minor_versions_require_audit"] is True
    assert policy["future_major_versions_require_audit"] is True
    assert policy["native_validation"]["required"] is True
    assert policy["native_validation"]["status"] == "pending_self_hosted_ue5_9_runner"
    assert policy["native_validation"]["validated_versions"] == []
    assert policy["native_validation"]["pending_versions"] == ["5.6", "5.9"]
    assert "Unreal Engine 4.x" in policy["excluded_without_separate_adapter"]
    assert "Unreal Engine 6.x and later major versions" in policy["excluded_without_separate_adapter"]


def test_policy_has_explicit_legacy_modern_and_forward_ue5_bands():
    policy = json.loads(POLICY.read_text(encoding="utf-8"))
    bands = {entry["label"]: entry["range"] for entry in policy["bands"]}
    assert bands == {
        "UE5Legacy": "5.0-5.3",
        "UE5Modern": "5.4-5.6",
        "UE5Latest": "5.7-5.9",
    }


def test_sample_project_defaults_to_latest_released_ue5_target():
    project = json.loads((ROOT / "Unreal" / "AutoMindAICompanionSample" / "AutoMindAICompanionSample.uproject").read_text(encoding="utf-8"))
    assert project["EngineAssociation"] == "5.9"


def test_runtime_compatibility_header_does_not_pin_minor_version():
    source = HEADER.read_text(encoding="utf-8")
    assert "ENGINE_MAJOR_VERSION < 5" in source
    assert "GetMajor() == 5" in source
    assert "GetMinor()" in source
    assert "GetMinor() <= 9" in source
    assert "UE5Latest" in source


def test_generic_build_script_detects_engine_version_and_separates_packages():
    source = BUILD_SCRIPT.read_text(encoding="utf-8")
    assert "UnrealEditor.exe" in source
    assert "RunUAT.bat" in source
    assert "versionMatch" in source
    assert "$major -ne 5 -or $minor -gt 9" in source
    assert "5.10+ requires a compatibility audit" in source
    assert 'UE$major.$minor-$TargetPlatform' in source
    assert "RequiredVersion" in source

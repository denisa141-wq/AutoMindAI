from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/EyeOpticsMaterialComponent.h"
CPP = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/EyeOpticsMaterialComponent.cpp"
DOC = ROOT / "Unreal/AutoMindAICompanion/EYE_OPTICS_MATERIAL_PARAMETERS.md"

def require(condition, message):
    if not condition:
        raise SystemExit(message)

h = HEADER.read_text(encoding="utf-8")
c = CPP.read_text(encoding="utf-8")
d = DOC.read_text(encoding="utf-8")
for name in ("IrisBaseColor", "ScleraTint", "PupilDiameter", "IrisFiberStrength",
             "LimbalRingStrength", "ScleraVesselStrength", "CorneaWetness", "CorneaRoughness"):
    require(name in c and name in d, f"Missing material parameter: {name}")
require("FMath::IsFinite(NormalizedLuminance)" in c, "Luminance must reject non-finite input")
require("0.82f - 0.54f * Luminance" in c, "Expected bright-to-constricted pupil mapping missing")
require("FMath::Exp(-Speed * Dt)" in c, "Pupil response must be frame-rate independent")
require("CreateAndSetMaterialInstanceDynamic" in c, "Dynamic material instances are not created")
require("camera" in d.lower() and "does not" in d.lower(), "Privacy boundary must be documented")
print("eye_optics_material_contract: PASS")

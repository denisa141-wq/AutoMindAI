from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion"
BRIDGE_CPP = PLUGIN / "Private/MhrExpressionRuntimeComponent.cpp"
BRIDGE_H = PLUGIN / "Public/MhrExpressionRuntimeComponent.h"
AVATAR_CPP = PLUGIN / "Private/AvatarFaceAnimationComponent.cpp"
AVATAR_H = PLUGIN / "Public/AvatarFaceAnimationComponent.h"
FACE_CPP = PLUGIN / "Private/FaceCurveDriverComponent.cpp"
FACE_H = PLUGIN / "Public/FaceCurveDriverComponent.h"
ARKIT_CPP = PLUGIN / "Private/MhrArkitExpressionProviderComponent.cpp"
ARKIT_H = PLUGIN / "Public/MhrArkitExpressionProviderComponent.h"
MANIFEST = ROOT / "FILE_MANIFEST.txt"


class MhrUnrealRuntimeBridgeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bridge_cpp = BRIDGE_CPP.read_text(encoding="utf-8")
        cls.bridge_h = BRIDGE_H.read_text(encoding="utf-8")
        cls.avatar_cpp = AVATAR_CPP.read_text(encoding="utf-8")
        cls.avatar_h = AVATAR_H.read_text(encoding="utf-8")
        cls.face_cpp = FACE_CPP.read_text(encoding="utf-8")
        cls.face_h = FACE_H.read_text(encoding="utf-8")
        cls.arkit_cpp = ARKIT_CPP.read_text(encoding="utf-8")
        cls.arkit_h = ARKIT_H.read_text(encoding="utf-8")
        cls.manifest = MANIFEST.read_text(encoding="utf-8")

    def test_bridge_accepts_only_the_72_coefficient_contract(self):
        self.assertIn("Coefficients.Num() != 72", self.bridge_cpp)
        self.assertIn("expected exactly 72 expression coefficients", self.bridge_cpp)

    def test_fourteen_reviewed_channels_match_the_mhr_contract(self):
        expected = {
            "browDownLeft": 0,
            "browDownRight": 1,
            "cheekPuffLeft": 2,
            "cheekPuffRight": 3,
            "eyeBlinkLeft": 12,
            "eyeBlinkRight": 13,
            "browInnerUpLeft": 22,
            "browInnerUpRight": 23,
            "jawOpen": 24,
            "mouthFrownLeft": 30,
            "mouthFrownRight": 31,
            "mouthSmileLeft": 32,
            "mouthSmileRight": 33,
        }
        for channel, index in expected.items():
            with self.subTest(channel=channel):
                self.assertIn(f'TEXT("{channel}"), {index}', self.bridge_cpp)
        self.assertIn('MorphWeights.Add(TEXT("mouthPucker")', self.bridge_cpp)
        self.assertIn("SafeWeight(Coefficients[40]) + SafeWeight(Coefficients[41])", self.bridge_cpp)
        self.assertIn("* 0.5f", self.bridge_cpp)

    def test_unsupported_tongue_targets_are_not_fabricated(self):
        bindings = self.bridge_cpp.split("constexpr FMhrMorphBinding MhrBindings[]", 1)[1].split("};", 1)[0]
        for target in ("tongueOut", "tongueUp", "tongueDown", "tongueCurl"):
            self.assertNotIn(target, bindings)

    def test_bridge_routes_to_exactly_one_existing_output_path(self):
        self.assertIn("EMhrExpressionOutput::AvatarMorphTargets", self.bridge_cpp)
        self.assertIn("EMhrExpressionOutput::MetaHumanFaceCurves", self.bridge_cpp)
        self.assertIn("AvatarFaceComponent->SetExternalMorphWeights(MorphWeights)", self.bridge_cpp)
        self.assertIn("FaceCurveDriver->SetExternalFaceCurves(FaceCurves)", self.bridge_cpp)
        self.assertIn("enum class EMhrExpressionOutput", self.bridge_h)

    def test_generic_avatar_external_layer_uses_existing_morph_writer(self):
        self.assertIn("SetExternalMorphWeights", self.avatar_h)
        self.assertIn("ClearExternalMorphWeights", self.avatar_h)
        self.assertIn("ExternalMorphWeights", self.avatar_cpp)
        self.assertIn("Desired.FindOrAdd(Pair.Key)", self.avatar_cpp)
        self.assertIn("FaceMesh->SetMorphTarget(*MorphName", self.avatar_cpp)
        self.assertIn("Current.Value, 0.0f", self.avatar_cpp)
        self.assertIn('MorphNames.Add(TEXT("cheekPuffLeft")', self.avatar_cpp)
        self.assertIn('MorphNames.Add(TEXT("cheekPuffRight")', self.avatar_cpp)

    def test_metahuman_external_layer_is_smoothed_and_composed(self):
        self.assertIn("SetExternalFaceCurves", self.face_h)
        self.assertIn("ClearExternalFaceCurves", self.face_h)
        self.assertIn("SmoothedExternalFaceCurves", self.face_h)
        self.assertIn("FMath::FInterpTo(ExternalCurve.Value", self.face_cpp)
        self.assertIn("Combined = FMath::Max(Combined, ExternalCurve.Value)", self.face_cpp)
        self.assertIn("EvaluateSpeechCurves(FaceCurves, DeltaTime)", self.face_cpp)

    def test_clear_releases_external_curves_to_neutral(self):
        apply = self.face_cpp.split("void UFaceCurveDriverComponent::ApplyCurrentCurves", 1)[1]
        self.assertIn("ExternalFaceCurves.FindRef(ExternalCurve.Key)", apply)
        self.assertIn("ClearExternalFaceCurves", self.face_cpp)
        self.assertIn("ExternalMorphWeights.Reset()", self.avatar_cpp)

    def test_meta_human_curve_inventory_preflight_is_exposed(self):
        self.assertIn("GetMetaHumanCurveInventoryWarnings", self.bridge_h)
        self.assertIn("AvailableCurveNames", self.bridge_cpp)
        self.assertIn("Available.Contains(*CurveName)", self.bridge_cpp)

    def test_manifest_registers_both_new_runtime_files(self):
        self.assertIn("Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/MhrExpressionRuntimeComponent.cpp", self.manifest)
        self.assertIn("Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/MhrExpressionRuntimeComponent.h", self.manifest)



    def test_arkit_adapter_maps_only_reviewed_direct_channels(self):
        expected = {
            "browDownLeft": 0, "browDownRight": 1,
            "eyeBlinkLeft": 12, "eyeBlinkRight": 13,
            "jawOpen": 24, "mouthFrownLeft": 30, "mouthFrownRight": 31,
            "mouthSmileLeft": 32, "mouthSmileRight": 33,
        }
        for channel, index in expected.items():
            with self.subTest(channel=channel):
                self.assertIn(f'TEXT("{channel}"), {index}', self.arkit_cpp)
        self.assertIn("MhrPuckerLeftIndex = 40", self.arkit_cpp)
        self.assertIn("MhrPuckerRightIndex = 41", self.arkit_cpp)
        self.assertIn('FName(TEXT("mouthPucker"))', self.arkit_cpp)
        self.assertNotIn("cheekPuffLeft", self.arkit_cpp)
        self.assertNotIn("browInnerUpLeft", self.arkit_cpp)

    def test_arkit_adapter_rejects_missing_nonfinite_and_out_of_range_channels(self):
        self.assertIn("!Weight || !FMath::IsFinite(*Weight) || *Weight < 0.0f || *Weight > 1.0f", self.arkit_cpp)
        self.assertIn("!Pucker || !FMath::IsFinite(*Pucker) || *Pucker < 0.0f || *Pucker > 1.0f", self.arkit_cpp)
        self.assertIn("FrameIndex <= LastFrameIndex", self.arkit_cpp)

    def test_arkit_adapter_uses_existing_single_face_writer_and_times_out(self):
        self.assertIn("ExpressionRuntime->SetExternalProviderActive(true)", self.arkit_cpp)
        self.assertIn("ExpressionRuntime->SubmitExpressionCoefficients(Coefficients)", self.arkit_cpp)
        self.assertIn("ExpressionRuntime->SetExternalProviderActive(false)", self.arkit_cpp)
        self.assertIn("ExpressionRuntime->ClearExpression()", self.arkit_cpp)
        self.assertIn("FrameTimeoutSeconds", self.arkit_cpp)
        self.assertIn("StopProvider()", self.arkit_cpp)
        self.assertIn("SetExternalProviderActive(bool bActive)", self.bridge_h)
        self.assertIn("if (bExternalProviderActive) return;", self.bridge_cpp)

    def test_arkit_adapter_is_experimental_and_game_thread_scoped(self):
        self.assertIn("SubmitArkitBlendshapeFrame", self.arkit_h)
        self.assertIn("marshal SDK callbacks before invoking", self.arkit_h)
        self.assertIn("MhrExpressionRuntimeComponent", self.arkit_h)

if __name__ == "__main__":
    unittest.main()

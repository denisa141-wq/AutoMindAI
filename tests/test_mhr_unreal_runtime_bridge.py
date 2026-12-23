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

    def test_mhr_semantic_mode_routes_gaze_through_existing_face_writer(self):
        submit = self.bridge_cpp.split(
            "bool UMhrExpressionRuntimeComponent::SubmitExpressionCoefficients", 1
        )[1].split(
            "bool UMhrExpressionRuntimeComponent::SubmitAudio2FaceBlendshapeFrame", 1
        )[0]
        self.assertIn("AvatarFaceComponent->SetGaze(Horizontal, Vertical)", submit)
        self.assertIn("SafeSignedWeight(Coefficients[16])", submit)
        self.assertIn("SafeSignedWeight(Coefficients[17])", submit)
        self.assertIn("SafeSignedWeight(Coefficients[18])", submit)
        self.assertIn("SafeSignedWeight(Coefficients[19])", submit)
        self.assertIn("SafeSignedWeight(Coefficients[14])", submit)
        self.assertIn("SafeSignedWeight(Coefficients[15])", submit)
        self.assertIn("SafeSignedWeight(Coefficients[20])", submit)
        self.assertIn("SafeSignedWeight(Coefficients[21])", submit)
        self.assertIn("AvatarFaceComponent->SetExternalMorphWeights(MorphWeights)", submit)

    def test_metahuman_mode_routes_mhr_gaze_through_existing_anim_bp_interface(self):
        submit = self.bridge_cpp.split(
            "bool UMhrExpressionRuntimeComponent::SubmitExpressionCoefficients", 1
        )[1].split(
            "bool UMhrExpressionRuntimeComponent::SubmitAudio2FaceBlendshapeFrame", 1
        )[0]
        self.assertIn("FaceCurveDriver->SetExternalMhrGaze(Horizontal, Vertical)", submit)
        for index in (14, 15, 16, 17, 18, 19, 20, 21):
            self.assertIn(f"SafeSignedWeight(Coefficients[{index}])", submit)
        self.assertIn("FaceCurveDriver->SetExternalFaceCurves(FaceCurves)", submit)
        self.assertIn("FaceCurveDriver->ClearExternalMhrGaze()", self.bridge_cpp)

    def test_metahuman_external_gaze_is_additive_bounded_and_smoothed(self):
        self.assertIn("SetExternalMhrGaze(float Horizontal, float Vertical)", self.face_h)
        self.assertIn("ClearExternalMhrGaze()", self.face_h)
        self.assertIn("FMath::Clamp(Horizontal, -1.0f, 1.0f)", self.face_cpp)
        self.assertIn("FMath::Clamp(Vertical, -1.0f, 1.0f)", self.face_cpp)
        self.assertIn("ExternalMhrGazeHorizontal * 25.0f", self.face_cpp)
        self.assertIn("ExternalMhrGazeVertical * 15.0f", self.face_cpp)
        self.assertIn("Smooth(GazeParameters.LeftYawDegrees", self.face_cpp)
        self.assertIn("Smooth(GazeParameters.RightPitchDegrees", self.face_cpp)

    def test_mhr_semantic_clear_resets_gaze_on_existing_face_writer(self):
        clear = self.bridge_cpp.split(
            "void UMhrExpressionRuntimeComponent::ClearExpression", 1
        )[1].split(
            "TArray<FString> UMhrExpressionRuntimeComponent::GetMetaHumanCurveInventoryWarnings", 1
        )[0]
        self.assertIn("AvatarFaceComponent->SetGaze(0.0f, 0.0f)", clear)

    def test_submit_expression_coefficients_has_no_validation_only_code(self):
        submit = self.bridge_cpp.split(
            "bool UMhrExpressionRuntimeComponent::SubmitExpressionCoefficients", 1
        )[1].split(
            "bool UMhrExpressionRuntimeComponent::SubmitAudio2FaceBlendshapeFrame", 1
        )[0]
        self.assertNotIn("Warnings", submit)
        self.assertNotIn("return Warnings", submit)

    def test_audio2face_metahuman_target_guard_is_not_duplicated(self):
        submit = self.bridge_cpp.split(
            "bool UMhrExpressionRuntimeComponent::SubmitAudio2FaceBlendshapeFrame", 1
        )[1].split("void UMhrExpressionRuntimeComponent::ClearExpression", 1)[0]
        self.assertEqual(
            submit.count("if (!FaceCurveDriver || FaceCurveDriver->bApplyAsMorphTargets ||"),
            0,
        )
        self.assertIn("OutputMode != EMhrExpressionOutput::MetaHumanFaceCurves", submit)
        self.assertIn("!FaceCurveDriver || FaceCurveDriver->bApplyAsMorphTargets", submit)

    def test_host_frames_are_ignored_when_audio2face_is_selected(self):
        handler = self.bridge_cpp.split(
            "void UMhrExpressionRuntimeComponent::HandleMhrExpressionFrame", 1
        )[1].split(
            "float UMhrExpressionRuntimeComponent::SafeWeight", 1
        )[0]
        self.assertIn(
            "InputProvider != EMhrExpressionInput::CompanionMhr72", handler
        )
        submit = self.bridge_cpp.split(
            "bool UMhrExpressionRuntimeComponent::SubmitExpressionCoefficients", 1
        )[1].split(
            "bool UMhrExpressionRuntimeComponent::SubmitAudio2FaceBlendshapeFrame", 1
        )[0]
        self.assertIn(
            "InputProvider != EMhrExpressionInput::CompanionMhr72", submit
        )

    def test_audio2face_timeout_switches_back_to_host_provider(self):
        tick = self.bridge_cpp.split(
            "void UMhrExpressionRuntimeComponent::TickComponent", 1
        )[1].split(
            "void UMhrExpressionRuntimeComponent::BeginPlay", 1
        )[0]
        self.assertIn("ClearExpression();", tick)
        self.assertIn(
            "InputProvider = EMhrExpressionInput::CompanionMhr72;", tick
        )

    def test_manifest_registers_both_new_runtime_files(self):
        self.assertIn("Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/MhrExpressionRuntimeComponent.cpp", self.manifest)
        self.assertIn("Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/MhrExpressionRuntimeComponent.h", self.manifest)


if __name__ == "__main__":
    unittest.main()

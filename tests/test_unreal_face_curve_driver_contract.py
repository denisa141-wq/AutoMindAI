from pathlib import Path
import unittest


ROOT = Path(__file__).resolve().parents[1]
CPP = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/FaceCurveDriverComponent.cpp"
HEADER = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Public/FaceCurveDriverComponent.h"


class FaceCurveDriverContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cpp = CPP.read_text(encoding="utf-8")
        cls.header = HEADER.read_text(encoding="utf-8")

    def test_all_eight_emotion_channels_are_declared(self):
        channels = ("joy", "sadness", "surprise", "empathy", "interest",
                    "fatigue", "motivation", "curiosity")
        for channel in channels:
            with self.subTest(channel=channel):
                self.assertIn(f'TEXT("{channel}")', self.cpp)

    def test_uses_current_versioned_host_payload(self):
        self.assertIn('TryGetObjectField(TEXT("payload")', self.cpp)
        self.assertIn('TryGetObjectField(TEXT("emotion")', self.cpp)
        self.assertNotIn('TryGetObjectField(TEXT("emotions")', self.cpp)

    def test_rejects_non_finite_and_clamps_channel_values(self):
        self.assertIn("FMath::IsFinite(Value)", self.cpp)
        self.assertIn("FMath::Clamp(static_cast<float>(Value), 0.0f, 1.0f)", self.cpp)

    def test_smoothing_and_delegate_lifecycle_are_present(self):
        self.assertIn("FMath::FInterpTo", self.cpp)
        self.assertIn("OnAvatarState.AddDynamic", self.cpp)
        self.assertIn("OnAvatarState.RemoveDynamic", self.cpp)

    def test_curve_outputs_are_additive_and_clamped(self):
        self.assertIn("FaceCurves.FindOrAdd(Mapping.CurveName) += Contribution", self.cpp)
        self.assertIn("Curve.Value = FMath::Clamp(Curve.Value, 0.0f, 1.0f)", self.cpp)

    def test_blueprint_and_morph_target_interfaces_exist(self):
        self.assertIn("GetFaceCurves() const", self.header)
        self.assertIn("bApplyAsMorphTargets", self.header)
        self.assertIn("ResetMappingsToSuggestedDefaults", self.header)

    def test_test_avatar_rejects_non_finite_emotion_values(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/CompanionTestAvatar.cpp").read_text(encoding="utf-8")
        self.assertIn("FMath::IsFinite(N)", source)
        self.assertIn("return 0.0f", source)

    def test_emotion_component_rejects_non_finite_emotion_values(self):
        source = (ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion/Private/EmotionAvatarComponent.cpp").read_text(encoding="utf-8")
        self.assertIn("FMath::IsFinite(V)", source)
        self.assertIn("Out = 0.0f", source)

    def test_additive_curve_math(self):
        contributions = (0.8 * 0.75, 0.4 * 0.5, 0.15 * 1.0)
        self.assertAlmostEqual(min(1.0, sum(contributions)), 0.95)
        self.assertEqual(min(1.0, 0.8 + 0.7), 1.0)


if __name__ == "__main__":
    unittest.main()

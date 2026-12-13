from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
PLUGIN = ROOT / "Unreal/AutoMindAICompanion/Source/AutoMindAICompanion"
CLIENT_H = PLUGIN / "Public/CompanionClientSubsystem.h"
CLIENT_CPP = PLUGIN / "Private/CompanionClientSubsystem.cpp"
MHR_H = PLUGIN / "Public/MhrExpressionRuntimeComponent.h"
MHR_CPP = PLUGIN / "Private/MhrExpressionRuntimeComponent.cpp"
CI = ROOT / ".github/workflows/ci.yml"
MANIFEST = ROOT / "FILE_MANIFEST.txt"


class MhrExpressionTransportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.client_h = CLIENT_H.read_text(encoding="utf-8")
        cls.client_cpp = CLIENT_CPP.read_text(encoding="utf-8")
        cls.mhr_h = MHR_H.read_text(encoding="utf-8")
        cls.mhr_cpp = MHR_CPP.read_text(encoding="utf-8")
        cls.ci = CI.read_text(encoding="utf-8")
        cls.manifest = MANIFEST.read_text(encoding="utf-8")

    def test_authenticated_protocol_dispatches_expression_and_clear_events(self):
        self.assertIn("OnMhrExpressionFrame.Broadcast(Message)", self.client_cpp)
        self.assertIn('Type == TEXT("avatar.mhr.expression")', self.client_cpp)
        self.assertIn('Type == TEXT("avatar.mhr.expression.cleared")', self.client_cpp)
        self.assertIn("FMhrExpressionFrameReceived OnMhrExpressionFrame", self.client_h)

    def test_runtime_component_subscribes_and_unsubscribes_safely(self):
        self.assertIn("OnMhrExpressionFrame.AddDynamic", self.mhr_cpp)
        self.assertIn("OnMhrExpressionFrame.RemoveDynamic", self.mhr_cpp)
        self.assertIn("HandleMhrExpressionFrame", self.mhr_h)
        self.assertIn("virtual void EndPlay", self.mhr_h)

    def test_frame_is_validated_before_forwarding(self):
        self.assertIn('TryGetArrayField(TEXT("coefficients")', self.mhr_cpp)
        self.assertIn("Values->Num() != 72", self.mhr_cpp)
        self.assertIn("Value->Type != EJson::Number", self.mhr_cpp)
        self.assertIn("FMath::IsFinite(Number)", self.mhr_cpp)
        self.assertIn("SubmitExpressionCoefficients(Coefficients)", self.mhr_cpp)

    def test_clear_event_releases_external_expression_layer(self):
        self.assertIn('Type == TEXT("avatar.mhr.expression.cleared")', self.mhr_cpp)
        self.assertIn("ClearExpression();", self.mhr_cpp)

    def test_ci_and_manifest_include_transport_contract(self):
        self.assertIn("tests/test_mhr_expression_transport.py", self.ci)
        self.assertIn("tests/test_mhr_expression_transport.py", self.manifest)


if __name__ == "__main__":
    unittest.main()

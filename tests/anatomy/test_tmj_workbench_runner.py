import ast
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
RUNNER = ROOT / "tools/anatomy/tmj_workbench/run_tmj_workbench.py"
README = ROOT / "tools/anatomy/tmj_workbench/README_RU.md"


class UnifiedTmjWorkbenchContractTests(unittest.TestCase):
    def test_runner_is_valid_python(self):
        ast.parse(RUNNER.read_text(encoding="utf-8"))

    def test_runner_preserves_safety_contract(self):
        source = RUNNER.read_text(encoding="utf-8")
        for token in ("source_geometry_modified", "mhr_126_modified", "skin_weights_modified",
                      "units_axes_handedness_confirmed", "LANDMARKS_NOT_APPROVED", "UNKNOWN"):
            self.assertIn(token, source)

    def test_candidate_atlas_is_gated_by_exact_source_hashes(self):
        source = RUNNER.read_text(encoding="utf-8")
        self.assertIn("ROI_REFERENCE_SHA256", source)
        self.assertIn("roi_reference_matches(args.pair_glb, args.jaw_stl)", source)
        self.assertIn("if roi_reference_ok:", source)
        self.assertIn("BLOCKED_INPUT_HASH_DOES_NOT_MATCH_ROI_REFERENCE", source)

    def test_readme_documents_local_only_source_inputs(self):
        text = README.read_text(encoding="utf-8")
        self.assertIn("не входят в репозиторий", text)
        self.assertIn("run_tmj_workbench.py", text)


if __name__ == "__main__":
    unittest.main()

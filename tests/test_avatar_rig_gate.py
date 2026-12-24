import copy
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.avatar.validate_rig import catalog_names, check_assets, check_rig, weight_change


class RigGateTests(unittest.TestCase):
    def setUp(self):
        self.names = catalog_names()
        ordered = ["root"] + sorted(self.names - {"root"})
        # Synthetic rig: only the names are real.
        self.rig = {"bones": [{"name": n, "parent": None if n == "root" else "root"} for n in ordered],
                    "weights": [[["root", 0.5], [ordered[1], 0.5]], [["root", 1.0]]]}

    def errors(self, edit):
        rig = copy.deepcopy(self.rig)
        edit(rig)
        return " ".join(check_rig(rig, self.names, self.rig))

    def test_project_assets_only_use_mhr_bones(self):
        self.assertEqual(check_assets(), [])

    def test_valid_variant_passes(self):
        self.assertEqual(self.errors(lambda r: None), "")

    def test_damage_is_detected(self):
        cases = {
            "not MHR-126": lambda r: r["bones"].pop(),
            "weights sum": lambda r: r["weights"][1].__setitem__(0, ["root", 0.7]),
            "invalid weight": lambda r: r["weights"][1].__setitem__(0, ["root", float("nan")]),
            "unknown or repeated": lambda r: r["weights"][1].__setitem__(0, ["tail", 1.0]),
            "hierarchy changed": lambda r: r["bones"][2].__setitem__("parent", r["bones"][1]["name"]),
            "broken parent chain": lambda r: r["bones"][1].__setitem__("parent", r["bones"][1]["name"]),
            "vertex count changed": lambda r: r["weights"].pop(),
        }
        for message, edit in cases.items():
            with self.subTest(message):
                self.assertIn(message, self.errors(edit))

    def test_change_report(self):
        variant = copy.deepcopy(self.rig)
        variant["weights"][1] = [[variant["bones"][1]["name"], 1.0]]
        self.assertEqual(weight_change(self.rig, variant)["changed_vertices"], 1)


if __name__ == "__main__":
    unittest.main()

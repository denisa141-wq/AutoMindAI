import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.bind_balsam_avatar_morphs import TARGET_BINDINGS, bind_semantic_morphs


class BalsamSemanticMorphBindingTests(unittest.TestCase):
    def make_qml(self):
        blocks = "\n".join(
            f"    MorphTarget {{\n        id: {target_id}\n        attributes: MorphTarget.Position\n    }}"
            for target_id in TARGET_BINDINGS
        )
        return "import QtQuick3D\nNode {\n    id: node\n" + blocks + "\n}\n"

    def test_adds_root_properties_and_weight_bindings(self):
        result = bind_semantic_morphs(self.make_qml())
        self.assertEqual(result.count("property real "), 12)
        for target_id, prop in TARGET_BINDINGS.items():
            self.assertIn(f"id: {target_id}", result)
            self.assertIn(f"weight: node.{prop}", result)

    def test_fails_when_expected_target_is_missing(self):
        qml = self.make_qml().replace("id: morphTarget116", "id: removedTarget")
        with self.assertRaisesRegex(ValueError, "morphTarget116"):
            bind_semantic_morphs(qml)

    def test_fails_when_target_is_already_bound(self):
        qml = self.make_qml().replace(
            "id: morphTarget102\n        attributes:",
            "id: morphTarget102\n        weight: 0.5\n        attributes:",
        )
        with self.assertRaisesRegex(ValueError, "already has a weight binding"):
            bind_semantic_morphs(qml)

    def test_fails_without_expected_root(self):
        with self.assertRaisesRegex(ValueError, "root Node"):
            bind_semantic_morphs("Node { id: somethingElse }")


if __name__ == "__main__":
    unittest.main()

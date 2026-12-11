import re
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.bind_balsam_avatar_morphs import (
    ALL_PROPERTIES, NAMED_MODEL_BINDINGS, TARGET_BINDINGS, bind_semantic_morphs,
)


class BalsamSemanticMorphBindingTests(unittest.TestCase):
    def make_qml(self):
        blocks = "\n".join(
            f"    MorphTarget {{\n        id: {target_id}\n        attributes: MorphTarget.Position\n    }}"
            for target_id in TARGET_BINDINGS
        )
        return "import QtQuick3D\nNode {\n    id: node\n" + blocks + "\n}\n"

    def test_adds_root_properties_and_weight_bindings(self):
        result = bind_semantic_morphs(self.make_qml())
        self.assertEqual(result.count("property real "), len(ALL_PROPERTIES))
        for target_id, prop in TARGET_BINDINGS.items():
            self.assertIn(f"id: {target_id}", result)
            self.assertIn(f"weight: node.{prop}", result)

    def test_removes_only_conflicting_baked_weight_animations(self):
        qml = self.make_qml() + """
Timeline {
    KeyframeGroup {
        target: morphTarget102
        property: "weight"
        keyframeSource: "animations/morphTarget102_weight_0.qad"
    }
    KeyframeGroup {
        target: morphTarget183
        property: "weight"
        keyframeSource: "animations/morphTarget183_weight_0.qad"
    }
}
"""
        result = bind_semantic_morphs(qml)
        self.assertNotIn("target: morphTarget102", result)
        self.assertIn("target: morphTarget183", result)

    def test_preserves_nested_blocks_and_braces_inside_strings_and_comments(self):
        qml = self.make_qml().replace(
            "attributes: MorphTarget.Position",
            'attributes: MorphTarget.Position\n        note: "literal } { braces"\n        // } ignored comment',
            1,
        )
        result = bind_semantic_morphs(qml)
        self.assertIn('note: "literal } { braces"', result)
        self.assertIn("weight: node.eyeBlinkLeft", result)

    def test_missing_numeric_target_is_rejected(self):
        qml = self.make_qml().replace("id: morphTarget116", "id: removedTarget")
        with self.assertRaisesRegex(ValueError, "morphTarget116"):
            bind_semantic_morphs(qml)

    def test_conflicting_existing_weight_is_rejected(self):
        qml = self.make_qml().replace(
            "id: morphTarget102\n        attributes:",
            "id: morphTarget102\n        weight: 0.5\n        attributes:",
        )
        with self.assertRaisesRegex(ValueError, "conflicting weight"):
            bind_semantic_morphs(qml)

    def test_second_run_is_idempotent(self):
        first = bind_semantic_morphs(self.make_qml())
        second = bind_semantic_morphs(first)
        self.assertEqual(first, second)

    def make_tongue_qml(self, target_count=7):
        base = self.make_qml().rstrip()
        base = base[:-1]
        identifiers = ["morphTarget"] + [f"morphTarget{200 + i}" for i in range(target_count - 1)]
        declarations = "\n".join(
            f"    MorphTarget {{\n        id: {identifier}\n        attributes: MorphTarget.Position\n    }}"
            for identifier in identifiers
        )
        model = (
            '    Model {\n        objectName: "Tongue_Morphs"\n        morphTargets: ['
            + ", ".join(identifiers) + "]\n    }\n"
        )
        return base + "\n" + declarations + "\n" + model + "}\n", identifiers

    def test_binds_tongue_by_stable_model_name_and_shape_key_order(self):
        qml, identifiers = self.make_tongue_qml()
        result = bind_semantic_morphs(qml)
        for identifier, prop in zip(identifiers, NAMED_MODEL_BINDINGS["Tongue_Morphs"]):
            match = re.search(r"id: " + re.escape(identifier) + r"\b", result)
            self.assertIsNotNone(match, identifier)
            self.assertIn(f"weight: node.{prop}", result[match.start():match.start() + 140])

    def test_tongue_target_count_mismatch_is_rejected(self):
        qml, _ = self.make_tongue_qml(target_count=5)
        with self.assertRaisesRegex(ValueError, "expected 7"):
            bind_semantic_morphs(qml)

    def test_models_not_present_are_ignored_for_legacy_assets(self):
        result = bind_semantic_morphs(self.make_qml())
        self.assertNotIn("Tongue_Morphs", result)


if __name__ == "__main__":
    unittest.main()

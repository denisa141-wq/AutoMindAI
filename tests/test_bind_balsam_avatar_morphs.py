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

    def test_adds_root_properties_and_legacy_weight_bindings(self):
        result = bind_semantic_morphs(self.make_qml())
        self.assertEqual(result.count("property real "), len(ALL_PROPERTIES))
        for target_id, prop in TARGET_BINDINGS.items():
            self.assertIn(f"id: {target_id}", result)
            self.assertIn(f"weight: node.{prop}", result)

    def test_removes_only_baked_animations_for_bound_targets(self):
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

    def test_braces_inside_strings_and_comments_do_not_break_parsing(self):
        qml = self.make_qml().replace(
            "attributes: MorphTarget.Position",
            'attributes: MorphTarget.Position\n        note: "literal } { braces"\n        // } ignored comment',
            1,
        )
        result = bind_semantic_morphs(qml)
        self.assertIn('note: "literal } { braces"', result)
        self.assertIn("weight: node.eyeBlinkLeft", result)

    def test_missing_legacy_target_is_rejected(self):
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
        self.assertEqual(first, bind_semantic_morphs(first))

    def test_lip_binding_counts_match_balsam_imported_shape_keys(self):
        self.assertEqual(len(NAMED_MODEL_BINDINGS["UpperLip"]), 8)
        self.assertEqual(len(NAMED_MODEL_BINDINGS["LowerLip"]), 8)
        self.assertNotIn("jawOpen", NAMED_MODEL_BINDINGS["UpperLip"])
        self.assertNotIn("jawOpen", NAMED_MODEL_BINDINGS["LowerLip"])

    def test_eye_pupil_and_cheek_controls_are_in_the_rig_contract(self):
        self.assertEqual(NAMED_MODEL_BINDINGS["Pupil.L"][-1], "pupilDilate")
        self.assertEqual(NAMED_MODEL_BINDINGS["Pupil.R"][-1], "pupilDilate")
        self.assertIn("cheekPuffLeft", NAMED_MODEL_BINDINGS["Cheek_Morphs.L"])
        self.assertIn("cheekPuffRight", NAMED_MODEL_BINDINGS["Cheek_Morphs.R"])

    def test_eye_gaze_controls_bind_to_both_eye_joints(self):
        qml = self.make_qml().replace(
            "\n}\n",
            "\n    Node {\n        id: eye_L\n    }\n    Node {\n        id: eye_R\n    }\n}\n",
        )
        result = bind_semantic_morphs(qml)
        self.assertIn("// AutoMindAI semantic eye-gaze bindings", result)
        self.assertIn('target: eye_L; property: "eulerRotation"', result)
        self.assertIn('target: eye_R; property: "eulerRotation"', result)
        self.assertIn("property real gazeYaw: 0.0", result)
        self.assertIn("property real gazePitch: 0.0", result)

    def make_named_face_qml(self):
        qml = "import QtQuick3D\nNode {\n    id: node\n"
        all_ids = []
        for model_name, props in (
            ("Face_Morphs", NAMED_MODEL_BINDINGS["Face_Morphs"]),
            ("FaceLower_Morphs", NAMED_MODEL_BINDINGS["FaceLower_Morphs"]),
        ):
            start_id = 300 if model_name == "Face_Morphs" else 310
            ids = [f"morphTarget{start_id + i}" for i in range(len(props))]
            all_ids.extend(ids)
            source_name = "face_MorphsMesh_mesh.mesh" if model_name == "Face_Morphs" else "faceLower_MorphsMesh_mesh.mesh"
            qml += (
                f'    Model {{ source: "meshes/{source_name}"; '
                f'morphTargets: [{", ".join(ids)}] }}\n'
            )
        for identifier in all_ids:
            qml += f"    MorphTarget {{ id: {identifier}; attributes: MorphTarget.Position }}\n"
        return qml + "}\n", all_ids

    def test_named_face_models_bind_by_identity_not_numeric_ids(self):
        qml, identifiers = self.make_named_face_qml()
        result = bind_semantic_morphs(qml)
        for identifier, prop in zip(
            identifiers,
            NAMED_MODEL_BINDINGS["Face_Morphs"] + NAMED_MODEL_BINDINGS["FaceLower_Morphs"],
        ):
            self.assertIn(f"id: {identifier}", result)
            self.assertIn(f"weight: node.{prop}", result)
        self.assertNotIn("morphTarget102", result)

    def make_tongue_qml(self, target_count=7):
        qml = "import QtQuick3D\nNode {\n    id: node\n"
        identifiers = [f"morphTarget{400 + i}" for i in range(target_count)]
        jaw_ids = [f"morphTarget{500 + i}" for i in range(7)]
        mouth_ids = ["morphTarget600"]
        for name, ids in (
            ("MouthInterior", mouth_ids),
            ("Jaw_Morphs", jaw_ids),
            ("Tongue_Morphs", identifiers),
        ):
            if name == "MouthInterior":
                identity = 'source: "meshes/mouthInteriorMesh_mesh.mesh"'
            elif name == "Jaw_Morphs":
                identity = 'source: "meshes/jaw_MorphsMesh_mesh.mesh"'
            else:
                identity = 'objectName: "Tongue_Morphs"'
            qml += (
                f"    Model {{ {identity}; "
                f'morphTargets: [{", ".join(ids)}] }}\n'
            )
            for identifier in ids:
                qml += f"    MorphTarget {{ id: {identifier}; attributes: MorphTarget.Position }}\n"
        return qml + "}\n", identifiers

    def test_tongue_named_model_binds_by_shape_key_order(self):
        qml, identifiers = self.make_tongue_qml()
        # Legacy face ids are present as well so this synthetic model follows
        # the fallback path for the face while checking the named tongue mesh.
        qml = self.make_qml().replace("\n}\n", "\n}\n")[:-2] + qml.split("Node {\n    id: node\n",1)[1]
        result = bind_semantic_morphs(qml)
        for identifier, prop in zip(identifiers, NAMED_MODEL_BINDINGS["Tongue_Morphs"]):
            self.assertIn(f"id: {identifier}", result)
            self.assertIn(f"weight: node.{prop}", result)
        self.assertIn("weight: node.jawOpen", result)
        for prop in NAMED_MODEL_BINDINGS["Jaw_Morphs"]:
            self.assertIn(f"weight: node.{prop}", result)
        self.assertIn("weight: node.jawOpen", result)

    def test_tongue_target_count_mismatch_is_rejected(self):
        qml, _ = self.make_tongue_qml(target_count=5)
        qml = self.make_qml()[:-2] + qml.split("Node {\n    id: node\n",1)[1]
        with self.assertRaisesRegex(ValueError, "expected 7"):
            bind_semantic_morphs(qml)

    def test_lower_teeth_bind_jaw_and_tongue_out_morphs(self):
        qml = (
            "import QtQuick3D\\nNode {\\n    id: node\\n"
            '    Model { objectName: "Teeth_Lower"; morphTargets: [morphTarget700, morphTarget701] }\\n'
            "    MorphTarget { id: morphTarget700; attributes: MorphTarget.Position }\\n"
            "    MorphTarget { id: morphTarget701; attributes: MorphTarget.Position }\\n"
            "}\\n"
        )
        result = bind_semantic_morphs(qml)
        self.assertIn("weight: node.jawOpen", result)
        self.assertIn("weight: node.tongueOut", result)

    def test_legacy_assets_without_named_oral_models_still_bind(self):
        result = bind_semantic_morphs(self.make_qml())
        self.assertNotIn('objectName: "Tongue_Morphs"', result)


if __name__ == "__main__":
    unittest.main()

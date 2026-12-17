import unittest

from tools.validate_glb_transform_roundtrip import compare_report


def fixture():
    # Identity-scale source TRS translated in glTF Y-up coordinates.
    source = {
        "translation": [0.1, 1.5, 0.2],
        "rotation": [0.0, 0.0, 0.0, 1.0],
        "scale": [0.5, 0.5, 0.5],
    }
    # C * source * inverse(C): translation becomes [0.1, -0.2, 1.5].
    blender = [
        [0.5, 0.0, 0.0, 0.1],
        [0.0, 0.5, 0.0, -0.2],
        [0.0, 0.0, 0.5, 1.5],
        [0.0, 0.0, 0.0, 1.0],
    ]
    return {
        "source_glb_hierarchy_audit": {
            "targets": {
                "skull": {"node": source, "ancestors_root_to_parent": [{"translation": [1.0, 0.0, 0.0]}]},
                "mandible": {"node": source, "ancestors_root_to_parent": [{"translation": [1.0, 0.0, 0.0]}]},
            }
        },
        "mesh_objects": [
            {"name": "skull", "transform_audit": {"matrix_local": blender, "matrix_world": [[0.5, 0, 0, 1.1], [0, 0.5, 0, -0.2], [0, 0, 0.5, 1.5], [0, 0, 0, 1]]}},
            {"name": "mandible", "transform_audit": {"matrix_local": blender, "matrix_world": [[0.5, 0, 0, 1.1], [0, 0.5, 0, -0.2], [0, 0, 0.5, 1.5], [0, 0, 0, 1]]}},
        ],
    }


class TransformRoundtripTests(unittest.TestCase):
    def test_accepts_expected_y_up_to_z_up_conversion(self):
        result = compare_report(fixture())
        self.assertEqual(result["status"], "PASS")
        self.assertEqual(result["nodes"]["skull"]["max_abs_local_matrix_delta"], 0.0)
        self.assertEqual(result["nodes"]["skull"]["max_abs_world_matrix_delta"], 0.0)

    def test_null_trs_members_use_glTF_identity_defaults(self):
        report = fixture()
        report["source_glb_hierarchy_audit"]["targets"]["skull"]["node"] = {
            "translation": None, "rotation": None, "scale": None
        }
        report["source_glb_hierarchy_audit"]["targets"]["mandible"]["node"] = {
            "translation": None, "rotation": None, "scale": None
        }
        identity_blender = [
            [1.0, 0.0, 0.0, 1.0],
            [0.0, 1.0, 0.0, 0.0],
            [0.0, 0.0, 1.0, 0.0],
            [0.0, 0.0, 0.0, 1.0],
        ]
        for item in report["mesh_objects"]:
            item["transform_audit"]["matrix_local"] = [
                [1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0],
                [0.0, 0.0, 1.0, 0.0], [0.0, 0.0, 0.0, 1.0]
            ]
            item["transform_audit"]["matrix_world"] = identity_blender
        result = compare_report(report)
        self.assertEqual(result["status"], "PASS")

    def test_rejects_ancestor_world_transform_drift(self):
        report = fixture()
        report["mesh_objects"][0]["transform_audit"]["matrix_world"][0][3] += 0.01
        with self.assertRaisesRegex(ValueError, "source/import world transform mismatch"):
            compare_report(report)

    def test_rejects_imported_transform_drift(self):
        report = fixture()
        report["mesh_objects"][0]["transform_audit"]["matrix_local"][0][3] += 0.01
        with self.assertRaisesRegex(ValueError, "source/import transform mismatch"):
            compare_report(report)


if __name__ == "__main__":
    unittest.main()

import unittest

from tools.learning.avatar_realism.scene_audit_contract import validate_scene_report


def make_contract():
    bones = ["root", "c_head", "c_jaw"] + [f"joint_{i}" for i in range(123)]
    manifest = {
        "required_joints": list(bones),
        "muscle_system": {"deformation": "disabled"},
        "connective_tissue_system": {"deformation": "disabled"},
    }
    expression_map = {
        "channels": {
            "eyeBlinkLeft": {"mhr": ["eyesClosed_L"], "indices": [12]},
            "jawOpen": {"mhr": ["jawDrop"], "indices": [24]},
        }
    }
    expression_catalog = {
        "channels": [
            {"coefficient_index": 12, "shape_key": "shape_57"},
            {"coefficient_index": 24, "shape_key": "shape_69"},
        ]
    }
    report = {
        "armature_count": 1,
        "bone_count": 126,
        "bone_names": list(bones),
        "root_bones": ["root"],
        "jaw_parent": "c_head",
        "mesh_count": 1,
        "skinned_mesh_count": 1,
        "unbound_weighted_mesh_count": 0,
        "unweighted_vertices": 0,
        "invalid_weight_values": 0,
        "dangling_vertex_groups": 0,
        "non_normalized_vertices": 0,
        "shape_key_names": ["shape_57", "shape_69"],
        "source_asset_mutation": "none",
        "scene_saved": False,
    }
    return report, manifest, expression_map, expression_catalog


class ExistingAvatarSceneAuditTests(unittest.TestCase):
    def test_accepts_existing_native_mhr126_scene(self):
        report, manifest, expressions, catalog = make_contract()
        errors, warnings = validate_scene_report(report, manifest, expressions, catalog)
        self.assertEqual(errors, [])
        self.assertEqual(warnings, [
            "production muscle deformation is not declared enabled",
            "production tendon/ligament deformation is not declared enabled",
        ])

    def test_rejects_legacy_66_bone_rig(self):
        report, manifest, expressions, catalog = make_contract()
        report["bone_count"] = 66
        report["bone_names"] = report["bone_names"][:66]
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("126 bones" in item for item in errors))

    def test_rejects_missing_native_joint(self):
        report, manifest, expressions, catalog = make_contract()
        report["bone_names"].remove("joint_0")
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("missing required native joints" in item for item in errors))

    def test_rejects_malformed_joint_manifest_entries(self):
        report, manifest, expressions, catalog = make_contract()
        manifest["required_joints"][0] = {"unexpected": "object"}
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("126 unique required joints" in item for item in errors))

    def test_rejects_malformed_scene_bone_entries(self):
        report, manifest, expressions, catalog = make_contract()
        report["bone_names"][0] = {"unexpected": "object"}
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("126 unique entries" in item for item in errors))

    def test_rejects_wrong_jaw_parent(self):
        report, manifest, expressions, catalog = make_contract()
        report["jaw_parent"] = "root"
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("c_jaw parent" in item for item in errors))

    def test_rejects_weighted_mesh_without_native_armature_modifier(self):
        report, manifest, expressions, catalog = make_contract()
        report["unbound_weighted_mesh_count"] = 1
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("unbound_weighted_mesh_count" in item for item in errors))

    def test_rejects_unweighted_vertices(self):
        report, manifest, expressions, catalog = make_contract()
        report["unweighted_vertices"] = 1
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("unweighted_vertices" in item for item in errors))

    def test_rejects_invalid_weights(self):
        report, manifest, expressions, catalog = make_contract()
        report["invalid_weight_values"] = 1
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("invalid_weight_values" in item for item in errors))

    def test_rejects_dangling_vertex_groups(self):
        report, manifest, expressions, catalog = make_contract()
        report["dangling_vertex_groups"] = 1
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("dangling_vertex_groups" in item for item in errors))

    def test_missing_face_shapes_are_reported_without_hiding_rig_pass(self):
        report, manifest, expressions, catalog = make_contract()
        report["shape_key_names"] = ["shape_57"]
        errors, warnings = validate_scene_report(report, manifest, expressions, catalog)
        self.assertEqual(errors, [])
        self.assertTrue(any("facial expression shapes are absent" in item for item in warnings))

    def test_rejects_expression_map_index_missing_from_catalog(self):
        report, manifest, expressions, catalog = make_contract()
        expressions["channels"]["jawOpen"]["indices"] = [999]
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("absent from MHR catalog" in item for item in errors))

    def test_rejects_scene_mutation_or_save(self):
        report, manifest, expressions, catalog = make_contract()
        report["scene_saved"] = True
        errors, _ = validate_scene_report(report, manifest, expressions, catalog)
        self.assertTrue(any("must not save" in item for item in errors))


if __name__ == "__main__":
    unittest.main()

import unittest

from tools.build_opensim_mhr_anatomy_review_queue import build_queue, lexical_key, laterality


class OpenSimMhrReviewQueueTests(unittest.TestCase):
    def test_laterality_requires_explicit_suffix(self):
        self.assertEqual(laterality("soleus_l"), "left")
        self.assertEqual(laterality("soleus_right"), "right")
        self.assertEqual(laterality("soleus"), "midline_or_unspecified")

    def test_separator_normalization_does_not_infer_synonyms(self):
        self.assertEqual(lexical_key("Pectoralis Major"), "pectoralis_major")
        self.assertNotEqual(lexical_key("pec_major"), lexical_key("pectoralis_major"))

    def test_build_queue_fails_closed_and_preserves_rig(self):
        registry = {"status": "REFERENCE_REGISTRY_ONLY", "registry": [
            {"source_name": "soleus_l"}, {"source_name": "soleus_r"}
        ]}
        attachments = {"muscles": [{"canonical_name": "Soleus"}]}
        coarse = {"status": "COARSE_SEGMENT_PROXY_ONLY", "muscles": [
            {"id": "Deltoid_L", "segment_bones": ["l_clavicle", "l_uparm"]}
        ]}
        bones = {"expected_bone_count": 126, "bones": [
            {"name": "l_clavicle"}, {"name": "l_uparm"}
        ]}
        # Complete a 126-name synthetic canonical set; no production coordinates are involved.
        bones["bones"] += [{"name": f"test_bone_{i}"} for i in range(124)]
        result = build_queue(registry, attachments, coarse, bones)
        self.assertEqual(result["coverage"]["opensim_unique_muscles"], 2)
        self.assertEqual(result["coverage"]["explicit_left"], 1)
        self.assertEqual(result["coverage"]["explicit_right"], 1)
        self.assertEqual(result["coverage"]["anatomical_groups_assigned"], 0)
        self.assertFalse(result["mhr_rig"]["skin_weights_mutated"])

    def test_rejects_noncanonical_proxy_bone(self):
        registry = {"registry": [{"source_name": "soleus_l"}]}
        attachments = {"muscles": []}
        coarse = {"muscles": [{"id": "x", "segment_bones": ["not_a_bone"]}]}
        bones = {"expected_bone_count": 126, "bones": [{"name": f"b{i}"} for i in range(126)]}
        with self.assertRaises(ValueError):
            build_queue(registry, attachments, coarse, bones)


if __name__ == "__main__":
    unittest.main()

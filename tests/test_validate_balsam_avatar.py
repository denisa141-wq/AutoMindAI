import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.validate_balsam_avatar import model_morph_target_count


class BalsamMorphContractTests(unittest.TestCase):
    def test_matches_balsam_nose_bridge_binding_count(self):
        qml = """
        Model {
            objectName: "NoseBridge_Morphs"
            morphTargets: [morphTarget194, morphTarget195]
        }
        """
        self.assertEqual(model_morph_target_count(qml, "NoseBridge_Morphs"), 2)

    def test_counts_face_morph_bindings(self):
        qml = """
        Model {
            objectName: "Face_Morphs"
            morphTargets: [morphTarget102, morphTarget103, morphTarget104,
                           morphTarget105, morphTarget106, morphTarget107]
        }
        """
        self.assertEqual(model_morph_target_count(qml, "Face_Morphs"), 6)

    def test_missing_model_is_rejected(self):
        with self.assertRaises(SystemExit):
            model_morph_target_count("Node { }", "NoseBridge_Morphs")


if __name__ == "__main__":
    unittest.main()

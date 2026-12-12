import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.validate_avatar_geometry import validate_spatial_contract, EXPECTED_BINDINGS


def fixture():
    p = {
        "Face_Morphs": (0.0, 0.0, 1.98),
        "FaceLower_Morphs": (0.0, 0.0, 1.80),
        "EyeWhite.L": (-0.205, -0.355, 2.035),
        "EyeWhite.R": (0.205, -0.355, 2.035),
        "BrownIris.L": (-0.205, -0.407, 2.035),
        "BrownIris.R": (0.205, -0.407, 2.035),
        "UpperEyelid.L": (-0.205, -0.391, 2.07),
        "UpperEyelid.R": (0.205, -0.391, 2.07),
        "LowerEyelid.L": (-0.205, -0.389, 2.00),
        "LowerEyelid.R": (0.205, -0.389, 2.00),
        "NoseBridge_Morphs": (0.0, -0.382, 1.985),
        "NoseTip_Morphs": (0.0, -0.435, 1.925),
        "UpperLip": (0.0, -0.405, 1.835),
        "LowerLip": (0.0, -0.408, 1.795),
        "Jaw_Morphs": (0.0, -0.372, 1.735),
        "Philtrum_Morphs": (0.0, -0.399, 1.866),
        "Cheek_Morphs.L": (-0.255, -0.330, 1.875),
        "Cheek_Morphs.R": (0.255, -0.330, 1.875),
        "Neck mesh": (0.0, 0.0, 1.48),
        "HairCap": (0.0, 0.055, 2.26),
        "LongHair.L": (-0.43, 0.055, 1.83),
        "LongHair.R": (0.43, 0.055, 1.83),
        "AM_L_Eyebrow_Groom": (-0.205, -0.350, 2.165),
        "AM_R_Eyebrow_Groom": (0.205, -0.350, 2.165),
    }
    parents = {
        "Root": None, "Neck": "Root", "Head": "Neck",
        "Eye.L": "Head", "Eye.R": "Head",
        "Hair.Front.01": "Head", "Hair.Front.02": "Hair.Front.01",
        "Hair.Side.L.01": "Head", "Hair.Side.R.01": "Head",
    }
    return p, parents, dict(EXPECTED_BINDINGS)


class AvatarSpatialContractTests(unittest.TestCase):
    def test_valid_spatial_contract(self):
        positions, parents, bindings = fixture()
        self.assertEqual(
            validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings),
            [],
        )

    def test_rejects_reversed_face_direction(self):
        positions, parents, bindings = fixture()
        errors = validate_spatial_contract(positions, (0, 1, 0), (0, 0, 1), parents, bindings)
        self.assertTrue(any("forward" in error for error in errors))

    def test_rejects_swapped_eye_positions(self):
        positions, parents, bindings = fixture()
        positions["EyeWhite.L"], positions["EyeWhite.R"] = positions["EyeWhite.R"], positions["EyeWhite.L"]
        errors = validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings)
        self.assertTrue(any("opposite sides" in error for error in errors))

    def test_rejects_misaligned_nose(self):
        positions, parents, bindings = fixture()
        positions["NoseTip_Morphs"] = (0.20, -0.435, 1.925)
        errors = validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings)
        self.assertTrue(any("Nose center" in error for error in errors))

    def test_rejects_wrong_vertical_order(self):
        positions, parents, bindings = fixture()
        positions["LowerLip"] = (0.0, -0.408, 1.96)
        errors = validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings)
        self.assertTrue(any("vertically out of order" in error for error in errors))


    def test_accepts_articulated_neck_chain(self):
        positions, parents, bindings = fixture()
        parents.pop("Neck")
        parents["Pelvis"] = "Root"
        parents["Spine_01"] = "Pelvis"
        parents["Spine_02"] = "Spine_01"
        parents["Spine_03"] = "Spine_02"
        parents["Neck_01"] = "Spine_03"
        parents["Neck_02"] = "Neck_01"
        parents["Head"] = "Neck_02"
        self.assertEqual(
            validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings),
            [],
        )

    def test_rejects_incomplete_articulated_neck_chain(self):
        positions, parents, bindings = fixture()
        parents.pop("Neck")
        parents["Spine_02"] = "Spine_01"
        parents["Spine_03"] = "Spine_02"
        parents["Neck_01"] = "Spine_03"
        parents["Head"] = "Neck_01"
        errors = validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings)
        self.assertTrue(any("Missing articulated axial bone: Neck_02" in error for error in errors))
        self.assertTrue(any("Head must be parented to Neck_02" in error for error in errors))

    def test_rejects_wrong_bone_parent(self):
        positions, parents, bindings = fixture()
        parents["Head"] = "Root"
        errors = validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings)
        self.assertTrue(any("Head must be parented to Neck" in error for error in errors))

    def test_rejects_wrong_hair_skin_binding(self):
        positions, parents, bindings = fixture()
        bindings["LongHair.R"] = "Head"
        errors = validate_spatial_contract(positions, (0, -1, 0), (0, 0, 1), parents, bindings)
        self.assertTrue(any("LongHair.R must be weighted" in error for error in errors))


if __name__ == "__main__":
    unittest.main()

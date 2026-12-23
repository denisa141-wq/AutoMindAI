import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from import_opensim_muscle_paths import extract

FIXTURE = """<?xml version="1.0"?><OpenSimDocument><Model name="fixture">
<length_units>meters</length_units><ForceSet><objects>
<Millard2012EquilibriumMuscle name="biceps"><GeometryPath><PathPointSet><objects>
<PathPoint name="origin"><socket_parent_frame>/bodyset/humerus</socket_parent_frame><location>0.1 0.2 0.3</location></PathPoint>
<MovingPathPoint name="via"><socket_parent_frame>/bodyset/radius</socket_parent_frame><socket_x_coordinate>/jointset/elbow/flexion</socket_x_coordinate><x_location>0.1</x_location><y_location>0.2</y_location><z_location>0.3</z_location></MovingPathPoint>
<ConditionalPathPoint name="insert"><socket_parent_frame>/bodyset/radius</socket_parent_frame><location>0.2 0.3 0.4</location><socket_coordinate>/jointset/elbow/flexion</socket_coordinate><range>0.0 1.0</range></ConditionalPathPoint>
</objects></PathPointSet><PathWrapSet><objects><PathWrap name="wrap">
<socket_wrap_object>/bodyset/humerus/wrapobjectset/cylinder</socket_wrap_object>
</PathWrap></objects></PathWrapSet></GeometryPath></Millard2012EquilibriumMuscle>
</objects></ForceSet></Model></OpenSimDocument>"""


class OpenSimPathImportTests(unittest.TestCase):
    def make_model(self, xml):
        temp = tempfile.TemporaryDirectory()
        path = Path(temp.name) / "fixture.osim"
        path.write_text(xml, encoding="utf-8")
        self.addCleanup(temp.cleanup)
        return path

    def test_extracts_path_points_frames_wraps_and_dynamic_definitions(self):
        data = extract(self.make_model(FIXTURE))
        muscle = data["muscles"][0]
        self.assertEqual(data["muscle_count"], 1)
        self.assertEqual(len(muscle["path_points"]), 3)
        self.assertEqual(muscle["path_points"][0]["parent_frame"], "/bodyset/humerus")
        moving = muscle["path_points"][1]
        self.assertEqual(moving["point_type"], "MovingPathPoint")
        self.assertEqual(moving["dynamic_definition"]["socket_x_coordinate"], "/jointset/elbow/flexion")
        self.assertEqual(moving["coordinate_status"], "DYNAMIC_DEFINITION_PRESERVED_NOT_EVALUATED")
        conditional = muscle["path_points"][2]
        self.assertEqual(conditional["dynamic_definition"]["range"], "0.0 1.0")
        self.assertEqual(len(muscle["wrap_object_refs"]), 1)
        self.assertEqual(data["target"]["coordinate_conversion"], "NOT_PERFORMED")
        self.assertFalse(data["target"]["runtime_deformation_enabled"])

    def test_rejects_non_finite_coordinates(self):
        with self.assertRaises(ValueError):
            extract(self.make_model(FIXTURE.replace("0.1 0.2 0.3", "nan 0.2 0.3")))

    def test_rejects_wrong_coordinate_dimension(self):
        with self.assertRaises(ValueError):
            extract(self.make_model(FIXTURE.replace("0.1 0.2 0.3", "0.1 0.2")))

    def test_rejects_model_without_supported_muscles(self):
        with self.assertRaises(ValueError):
            extract(self.make_model('<OpenSimDocument><Model name="empty"/></OpenSimDocument>'))


if __name__ == "__main__":
    unittest.main()

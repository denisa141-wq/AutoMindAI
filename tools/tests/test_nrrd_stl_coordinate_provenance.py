import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "audit_nrrd_stl_coordinate_provenance.py"
SPEC = importlib.util.spec_from_file_location("coordinate_audit", SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class CoordinateAuditTests(unittest.TestCase):
    def test_reads_nrrd_spatial_fields(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "fixture.nrrd"
            path.write_bytes(
                b'NRRD0005\ntype: unsigned char\ndimension: 3\nspace: left-posterior-superior\n'
                b'space units: "mm" "mm" "mm"\nspace directions: (1,0,0) (0,1,0) (0,0,1)\n'
                b'space origin: (10,20,30)\nmeasurement frame: (1,0,0) (0,1,0) (0,0,1)\n\n' + b'\x00'
            )
            fields = MODULE.read_nrrd_header(path)
            self.assertEqual(fields["space"], "left-posterior-superior")
            self.assertEqual(fields["space origin"], "(10,20,30)")

    def test_reads_binary_stl_bounds(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "triangle.stl"
            header = b"fixture".ljust(80, b" ")
            triangle = struct.pack("<12fH", 0, 0, 1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0)
            path.write_bytes(header + struct.pack("<I", 1) + triangle)
            minimum, maximum, encoding, count = MODULE.parse_stl_bounds(path)
            self.assertEqual(encoding, "binary")
            self.assertEqual(count, 1)
            self.assertEqual(minimum, [0.0, 0.0, 0.0])
            self.assertEqual(maximum, [2.0, 3.0, 0.0])


if __name__ == "__main__":
    unittest.main()

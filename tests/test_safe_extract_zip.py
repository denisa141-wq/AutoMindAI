import stat
import tempfile
import unittest
import zipfile
from pathlib import Path
from tools.safe_extract_zip import safe_extract

class SafeZipExtractionTests(unittest.TestCase):
    def make_zip(self, root, entries):
        path = root / "input.zip"
        with zipfile.ZipFile(path, "w") as archive:
            for name, data in entries:
                archive.writestr(name, data)
        return path

    def test_extracts_regular_nested_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("bundle/a.txt", b"ok")])
            dest = root / "out"
            safe_extract(archive, dest)
            self.assertEqual((dest / "bundle/a.txt").read_bytes(), b"ok")

    def test_rejects_parent_traversal(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("../escape.txt", b"bad")])
            with self.assertRaises(ValueError):
                safe_extract(archive, root / "out")
            self.assertFalse((root / "escape.txt").exists())

    def test_rejects_absolute_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("/tmp/escape.txt", b"bad")])
            with self.assertRaises(ValueError):
                safe_extract(archive, root / "out")

    def test_rejects_duplicate_entries(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("same.txt", b"a"), ("same.txt", b"b")])
            with self.assertRaises(ValueError):
                safe_extract(archive, root / "out")

    def test_rejects_symlink_entries(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = root / "input.zip"
            info = zipfile.ZipInfo("link")
            info.create_system = 3
            info.external_attr = (stat.S_IFLNK | 0o777) << 16
            with zipfile.ZipFile(archive, "w") as zf:
                zf.writestr(info, "target")
            with self.assertRaises(ValueError):
                safe_extract(archive, root / "out")

if __name__ == "__main__":
    unittest.main()

import io
import stat
import tarfile
import tempfile
import unittest
import warnings
import zipfile
from pathlib import Path

from tools.safe_extract_zip import safe_extract


class SafeArchiveExtractionTests(unittest.TestCase):
    def make_zip(self, root, entries):
        path = root / "input.zip"
        with zipfile.ZipFile(path, "w") as archive:
            for name, data in entries:
                archive.writestr(name, data)
        return path

    def make_tar(self, root, entries, mode="w:gz"):
        path = root / "input.tar.gz"
        with tarfile.open(path, mode) as archive:
            for name, data, kind in entries:
                info = tarfile.TarInfo(name)
                if kind == "file":
                    info.size = len(data)
                    archive.addfile(info, io.BytesIO(data))
                elif kind == "dir":
                    info.type = tarfile.DIRTYPE
                    archive.addfile(info)
                elif kind == "symlink":
                    info.type = tarfile.SYMTYPE
                    info.linkname = data.decode()
                    archive.addfile(info)
                elif kind == "hardlink":
                    info.type = tarfile.LNKTYPE
                    info.linkname = data.decode()
                    archive.addfile(info)
        return path

    def test_extracts_regular_nested_zip_files_atomically(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("bundle/a.txt", b"ok")])
            dest = root / "out"
            self.assertEqual(safe_extract(archive, dest, "zip"), 1)
            self.assertEqual((dest / "bundle/a.txt").read_bytes(), b"ok")
            self.assertEqual(dest.stat().st_mode & 0o777, 0o700)

    def test_extracts_regular_tar_gz_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_tar(root, [("bundle/a.txt", b"ok", "file")])
            dest = root / "out"
            self.assertEqual(safe_extract(archive, dest, "tar.gz"), 1)
            self.assertEqual((dest / "bundle/a.txt").read_bytes(), b"ok")

    def test_rejects_parent_traversal_and_cleans_staging(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("safe.txt", b"ok"), ("../escape.txt", b"bad")])
            dest = root / "out"
            with self.assertRaises(ValueError):
                safe_extract(archive, dest, "zip")
            self.assertFalse((root / "escape.txt").exists())
            self.assertFalse(dest.exists())
            self.assertEqual(list(root.glob(".automindai-extract-*")), [])

    def test_rejects_absolute_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("/tmp/escape.txt", b"bad")])
            with self.assertRaises(ValueError):
                safe_extract(archive, root / "out", "zip")

    def test_rejects_duplicate_and_case_colliding_entries(self):
        for entries in [[("same.txt", b"a"), ("same.txt", b"b")],
                        [("Folder/a.txt", b"a"), ("folder/A.txt", b"b")]]:
            with self.subTest(entries=entries), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                with warnings.catch_warnings(record=True) as caught:
                    warnings.simplefilter("always", UserWarning)
                    archive = self.make_zip(root, entries)
                if entries[0][0] == entries[1][0]:
                    self.assertTrue(any("Duplicate name" in str(item.message) for item in caught))
                with self.assertRaises(ValueError):
                    safe_extract(archive, root / "out", "zip")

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
                safe_extract(archive, root / "out", "zip")
            self.assertFalse((root / "out").exists())

    def test_rejects_tar_symlink_and_hardlink(self):
        for kind in ("symlink", "hardlink"):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                archive = self.make_tar(root, [("link", b"target", kind)])
                with self.assertRaises(ValueError):
                    safe_extract(archive, root / "out", "tar.gz")
                self.assertFalse((root / "out").exists())

    def test_rejects_windows_device_names_and_invalid_components(self):
        for name in ("CON", "con.txt", "NUL.log", "COM1", "LPT9.txt",
                     "COM¹", "COM².txt", "COM³", "LPT¹", "LPT².log", "LPT³", "folder/name.", "folder/name ", "folder/a:b",
                     "folder/a?.txt", "folder\\escape.txt"):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                archive = self.make_zip(root, [(name, b"bad")])
                with self.assertRaises(ValueError):
                    safe_extract(archive, root / "out", "zip")

    def test_rejects_file_directory_prefix_conflict(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("node/child.txt", b"a"), ("node", b"b")])
            with self.assertRaises(ValueError):
                safe_extract(archive, root / "out", "zip")

    def test_refuses_existing_destination_and_symlink_archive(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("a.txt", b"ok")])
            destination = root / "out"
            destination.mkdir()
            (destination / "keep.txt").write_text("keep")
            with self.assertRaises(ValueError):
                safe_extract(archive, destination, "zip")
            self.assertEqual((destination / "keep.txt").read_text(), "keep")
            link = root / "link.zip"
            link.symlink_to(archive)
            with self.assertRaises(ValueError):
                safe_extract(link, root / "other", "zip")

    def test_normalizes_truncated_zip_and_tar_errors_and_cleans_staging(self):
        malformed_archives = (
            ("broken.zip", b"PK\x03\x04truncated", "zip"),
            ("broken.tar", b"not a valid tar archive", "tar"),
            # Auto-detection must not leak tarfile.ReadError for a damaged ZIP.
            ("damaged.zip", b"PK\x03\x04truncated", None),
        )
        for filename, payload, archive_format in malformed_archives:
            with self.subTest(filename=filename, archive_format=archive_format), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                archive = root / filename
                archive.write_bytes(payload)
                destination = root / "out"
                with self.assertRaisesRegex(ValueError, "malformed or truncated"):
                    safe_extract(archive, destination, archive_format)
                self.assertFalse(destination.exists())
                self.assertEqual(list(root.glob(".automindai-extract-*")), [])


    def test_closes_owned_archive_stream_when_destination_preparation_fails(self):
        from unittest.mock import patch

        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("a.txt", b"ok")])
            destination = root / "existing"
            destination.mkdir()
            opened = []
            original_open = Path.open

            def tracked_open(path, *args, **kwargs):
                handle = original_open(path, *args, **kwargs)
                opened.append(handle)
                return handle

            with patch("tools.safe_extract_zip.Path.open", new=tracked_open):
                with self.assertRaises(ValueError):
                    safe_extract(archive, destination, "zip")

            self.assertEqual(len(opened), 1)
            self.assertTrue(opened[0].closed)

    def test_rejects_unsupported_archive_format(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            archive = self.make_zip(root, [("a.txt", b"ok")])
            with self.assertRaises(ValueError):
                safe_extract(archive, root / "out", "rar")


if __name__ == "__main__":
    unittest.main()

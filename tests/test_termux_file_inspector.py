import pathlib
import tempfile
import unittest
import zipfile
from unittest import mock

from tools.termux_agent import file_inspector as inspector


class FileInspectorTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.temp.name)
        self.downloads = self.root / "downloads"
        self.downloads.mkdir()
        self.patch = mock.patch.object(inspector, "DOWNLOADS", self.downloads)
        self.patch.start()

    def tearDown(self):
        self.patch.stop()
        self.temp.cleanup()

    def test_lists_downloads_without_opening_symlinks(self):
        (self.downloads / "note.txt").write_text("hello")
        result = inspector.list_downloads()
        self.assertIn("note.txt", result)
        self.assertIn("FILE", result)

    def test_listing_is_capped(self):
        for index in range(inspector.MAX_LIST_ITEMS + 20):
            (self.downloads / f"item-{index:04d}.txt").touch()
        result = inspector.list_downloads()
        self.assertIn("ограничение", result)
        self.assertLessEqual(result.count("\n") + 1, inspector.MAX_LIST_ITEMS + 1)
        self.assertEqual(result.count("\n") + 1, inspector.MAX_LIST_ITEMS + 1)

    def test_rejects_parent_traversal(self):
        with self.assertRaises(inspector.InspectionError):
            inspector._safe_path("../outside")

    def test_lists_zip_without_extracting(self):
        archive = self.downloads / "sample.zip"
        with zipfile.ZipFile(archive, "w") as zf:
            zf.writestr("docs/readme.txt", "safe content")
        result = inspector.inspect_archive("sample.zip")
        self.assertIn("docs/readme.txt", result)
        self.assertFalse((self.downloads / "docs").exists())

    def test_preview_is_bounded_and_text_only(self):
        archive = self.downloads / "sample.zip"
        with zipfile.ZipFile(archive, "w") as zf:
            zf.writestr("readme.txt", "x" * 100000)
        result = inspector.inspect_archive("sample.zip", "readme.txt")
        self.assertIn("PREVIEW", result)
        self.assertLess(len(result), 40000)

    def test_rejects_symlink(self):
        outside = self.root / "outside.txt"
        outside.write_text("secret")
        (self.downloads / "link.txt").symlink_to(outside)
        with self.assertRaises(inspector.InspectionError):
            inspector._safe_path("link.txt")

    def test_lists_large_zip_member_metadata_without_extracting(self):
        archive = self.downloads / "large.zip"
        with zipfile.ZipFile(archive, "w"):
            pass
        huge = zipfile.ZipInfo("large.bin")
        huge.file_size = inspector.MAX_ENTRY_BYTES + 1
        with mock.patch.object(zipfile.ZipFile, "infolist", return_value=[huge]):
            result = inspector.inspect_archive("large.zip")
        self.assertIn("large.bin", result)
        self.assertIn(str(inspector.MAX_ENTRY_BYTES + 1), result)

    def test_rejects_symlink_in_parent_directory(self):
        outside = self.root / "outside"
        outside.mkdir()
        (outside / "secret.zip").write_bytes(b"not an archive")
        (self.downloads / "linked-dir").symlink_to(outside, target_is_directory=True)
        with self.assertRaises(inspector.InspectionError):
            inspector._safe_path("linked-dir/secret.zip")

    def test_zip_preview_rejects_symlink_members(self):
        archive = self.downloads / "symlink.zip"
        info = zipfile.ZipInfo("link.txt")
        info.create_system = 3
        info.external_attr = (0o120777 << 16)
        with zipfile.ZipFile(archive, "w") as zf:
            zf.writestr(info, "outside.txt")
        with self.assertRaises(inspector.InspectionError):
            inspector.inspect_archive("symlink.zip", "link.txt")

    def test_listing_escapes_control_characters_in_names(self):
        (self.downloads / "line\nbreak.txt").touch()
        result = inspector.list_downloads()
        self.assertNotIn("line\nbreak.txt", result)
        self.assertIn("\\n", result)

    def test_accepts_archive_size_up_to_20_gib(self):
        inspector._validate_archive_size(inspector.MAX_ARCHIVE_BYTES)

    def test_rejects_archive_over_20_gib(self):
        with self.assertRaisesRegex(inspector.InspectionError, "20 GiB"):
            inspector._validate_archive_size(inspector.MAX_ARCHIVE_BYTES + 1)

    def test_preview_precedes_long_zip_listing(self):
        archive = self.downloads / "many.zip"
        with zipfile.ZipFile(archive, "w") as zf:
            zf.writestr("README.md", "preview marker")
            for index in range(600):
                zf.writestr(f"folder/file-{index:04d}.txt", "x")
        result = inspector.inspect_archive("many.zip", "README.md")
        self.assertLess(result.index("PREVIEW"), result.index("folder/file-0000.txt"))
        self.assertIn("preview marker", result)

    def test_streaming_zip_report_is_written_incrementally(self):
        archive = self.downloads / "stream.zip"
        with zipfile.ZipFile(archive, "w") as zf:
            zf.writestr("a.txt", "alpha")
            zf.writestr("b.txt", "beta")
        with tempfile.TemporaryFile(mode="w+b") as output:
            written = inspector.inspect_archive_to_stream("stream.zip", output)
            output.seek(0)
            result = output.read().decode("utf-8")
            self.assertIn("a.txt", result)
            self.assertIn("b.txt", result)
            self.assertEqual(written, len(result.encode("utf-8")))

    def test_streaming_output_limit_is_enforced_in_bytes(self):
        archive = self.downloads / "bounded.zip"
        with zipfile.ZipFile(archive, "w") as zf:
            for index in range(30):
                zf.writestr(f"file-{index:03d}-" + ("я" * 100) + ".txt", "x")
        with tempfile.TemporaryFile(mode="w+b") as output:
            with mock.patch.object(inspector, "MAX_OUTPUT_BYTES", 512):
                written = inspector.inspect_archive_to_stream("bounded.zip", output)
            output.seek(0)
            data = output.read()
            self.assertLessEqual(written, 512)
            self.assertLessEqual(len(data), 512)
            self.assertTrue(data.decode("utf-8").endswith("output truncated by safety limit"))

    def test_tar_preview_remains_before_streamed_listing(self):
        import tarfile
        archive = self.downloads / "preview.tar"
        with tarfile.open(archive, "w") as tf:
            payload = b"tar preview marker"
            info = tarfile.TarInfo("README.txt")
            info.size = len(payload)
            import io
            tf.addfile(info, io.BytesIO(payload))
            extra = tarfile.TarInfo("later.txt")
            extra.size = 1
            tf.addfile(extra, io.BytesIO(b"x"))
        with tempfile.TemporaryFile(mode="w+b") as output:
            inspector.inspect_archive_to_stream("preview.tar", output, "README.txt")
            output.seek(0)
            result = output.read().decode("utf-8")
            self.assertLess(result.index("PREVIEW"), result.index("README.txt", result.index("PREVIEW")))
            self.assertIn("tar preview marker", result)

    def test_rejects_absolute_path(self):
        with self.assertRaises(inspector.InspectionError):
            inspector._safe_path("/etc/passwd")


if __name__ == "__main__":
    unittest.main()

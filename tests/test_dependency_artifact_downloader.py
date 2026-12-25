from __future__ import annotations

import hashlib
import tempfile
import unittest
from pathlib import Path

from tools.dependency_artifact_downloader import download_verified_artifact
from tools.dependency_release_resolver import ResolutionError


class FakeResponse:
    def __init__(self, body: bytes, url: str = "https://github.com/org/repo/releases/download/v1/file.zip",
                 headers: dict[str, str] | None = None, status: int = 200) -> None:
        self.body = body
        self.offset = 0
        self.url = url
        self.headers = headers if headers is not None else {"Content-Length": str(len(body))}
        self.status = status
        self.closed = False

    def __enter__(self):
        return self

    def __exit__(self, *_args) -> None:
        self.closed = True

    def geturl(self) -> str:
        return self.url

    def read(self, size: int = -1) -> bytes:
        if size < 0:
            size = len(self.body)
        chunk = self.body[self.offset:self.offset + size]
        self.offset += len(chunk)
        return chunk


class FakeOpener:
    def __init__(self, response: FakeResponse | None = None, error: Exception | None = None) -> None:
        self.response = response
        self.error = error

    def open(self, _request, timeout: int):
        if self.error:
            raise self.error
        assert self.response is not None
        return self.response


class ArtifactDownloaderTests(unittest.TestCase):
    URL = "https://github.com/org/repo/releases/download/v1/file.zip"
    HOSTS = ["github.com"]
    BODY = b"verified test artifact"

    def test_publishes_only_after_matching_digest_and_size(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            response = FakeResponse(self.BODY)
            result = download_verified_artifact(
                self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                1024, temp, expected_size=len(self.BODY), opener=FakeOpener(response),
            )
            self.assertTrue(result.is_file())
            self.assertEqual(result.read_bytes(), self.BODY)
            self.assertFalse(any(Path(temp).glob("*.part")))
            self.assertTrue(response.closed)

    def test_rejects_digest_mismatch_and_removes_partial_file(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, "0" * 64, self.HOSTS, 1024, temp, expected_size=len(self.BODY),
                    opener=FakeOpener(FakeResponse(self.BODY)),
                )
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_rejects_oversized_content_length_before_writing(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            response = FakeResponse(self.BODY, headers={"Content-Length": "2048"})
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, temp, expected_size=len(self.BODY), opener=FakeOpener(response),
                )
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_rejects_stream_exceeding_limit(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, temp, expected_size=len(self.BODY) - 1, opener=FakeOpener(FakeResponse(self.BODY, headers={"X-Test": "no-length"})),
                )
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_rejects_wrong_expected_size(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, temp, expected_size=len(self.BODY) + 1,
                    opener=FakeOpener(FakeResponse(self.BODY)),
                )
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_rejects_unallowlisted_final_redirect_url(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            response = FakeResponse(self.BODY, url="https://attacker.invalid/file.zip")
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, temp, expected_size=len(self.BODY), opener=FakeOpener(response),
                )
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_rejects_invalid_digest_before_network(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, "not-a-digest", self.HOSTS, 1024, temp, expected_size=len(self.BODY),
                    opener=FakeOpener(error=AssertionError("network must not be used")),
                )

    def test_rejects_non_200_status(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            response = FakeResponse(self.BODY, status=206)
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, temp, expected_size=len(self.BODY), opener=FakeOpener(response),
                )
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_rejects_malformed_content_length(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            response = FakeResponse(self.BODY, headers={"Content-Length": "unknown"})
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, temp, expected_size=len(self.BODY), opener=FakeOpener(response),
                )
            self.assertEqual(list(Path(temp).iterdir()), [])

    def test_rejects_existing_staging_directory_with_permissive_permissions(self) -> None:
        if __import__("os").name != "posix":
            self.skipTest("POSIX directory mode check is not applicable")
        with tempfile.TemporaryDirectory() as temp:
            staging = Path(temp) / "shared"
            staging.mkdir(mode=0o755)
            staging.chmod(0o755)
            with self.assertRaisesRegex(ResolutionError, "permissions must be private"):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, staging, expected_size=len(self.BODY),
                    opener=FakeOpener(error=AssertionError("network must not be used")),
                )
            self.assertEqual(list(staging.iterdir()), [])

    def test_rejects_symlink_staging_directory(self) -> None:
        with tempfile.TemporaryDirectory() as temp:
            target = Path(temp) / "target"
            target.mkdir()
            link = Path(temp) / "link"
            try:
                link.symlink_to(target, target_is_directory=True)
            except (OSError, NotImplementedError):
                self.skipTest("Directory symlinks are unavailable on this platform")
            with self.assertRaises(ResolutionError):
                download_verified_artifact(
                    self.URL, hashlib.sha256(self.BODY).hexdigest(), self.HOSTS,
                    1024, link, expected_size=len(self.BODY), opener=FakeOpener(FakeResponse(self.BODY)),
                )


if __name__ == "__main__":
    unittest.main()

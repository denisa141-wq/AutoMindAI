from __future__ import annotations

import unittest

from tools.dependency_github_release_resolver import resolve_github_release
from tools.dependency_release_resolver import ResolutionError


class GitHubReleaseResolverTests(unittest.TestCase):
    def setUp(self) -> None:
        self.package = {
            "id": "onnxruntime",
            "release_resolver": {
                "type": "github_release",
                "repository": "microsoft/onnxruntime",
                "max_asset_size_bytes": 500_000_000,
                "asset_allowed_hosts": ["github.com"],
                "asset_patterns": {
                    "windows": {"x64": r"onnxruntime-win-x64-1\.24\.0\.zip"},
                },
            },
        }
        self.document = {
            "tag_name": "v1.24.0",
            "draft": False,
            "prerelease": False,
            "assets": [{
                "id": 123,
                "name": "onnxruntime-win-x64-1.24.0.zip",
                "state": "uploaded",
                "size": 100_000,
                "digest": "sha256:" + "a" * 64,
                "browser_download_url": "https://github.com/microsoft/onnxruntime/releases/download/v1.24.0/onnxruntime-win-x64-1.24.0.zip",
                "content_type": "application/zip",
            }],
        }

    def test_resolves_exact_matching_asset_and_digest(self) -> None:
        result = resolve_github_release(self.package, self.document, "windows", "x64")
        self.assertEqual(result.repository, "microsoft/onnxruntime")
        self.assertEqual(result.version, "1.24.0")
        self.assertEqual(result.sha256, "a" * 64)
        self.assertEqual(result.asset_id, 123)

    def test_rejects_missing_digest(self) -> None:
        self.document["assets"][0]["digest"] = None
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")

    def test_rejects_non_sha256_digest(self) -> None:
        self.document["assets"][0]["digest"] = "sha512:" + "a" * 128
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")

    def test_rejects_unlisted_download_host(self) -> None:
        self.document["assets"][0]["browser_download_url"] = "https://attacker.invalid/file.zip"
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")

    def test_rejects_prerelease_or_draft(self) -> None:
        self.document["prerelease"] = True
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")
        self.document["prerelease"] = False
        self.document["draft"] = True
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")

    def test_rejects_ambiguous_matching_assets(self) -> None:
        self.document["assets"].append(dict(self.document["assets"][0], id=124))
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")

    def test_rejects_oversized_asset(self) -> None:
        self.document["assets"][0]["size"] = 500_000_001
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")

    def test_rejects_unsupported_platform_architecture(self) -> None:
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "linux", "x64")

    def test_rejects_url_from_different_repository_or_tag(self) -> None:
        self.document["assets"][0]["browser_download_url"] = (
            "https://github.com/attacker/other/releases/download/v1.24.0/onnxruntime-win-x64-1.24.0.zip"
        )
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")

    def test_rejects_non_object_release_metadata(self) -> None:
        with self.assertRaises((ResolutionError, AttributeError)):
            resolve_github_release(self.package, [], "windows", "x64")

    def test_rejects_invalid_release_tag(self) -> None:
        self.document["tag_name"] = "v1.25.0-rc1"
        with self.assertRaises(ResolutionError):
            resolve_github_release(self.package, self.document, "windows", "x64")


if __name__ == "__main__":
    unittest.main()

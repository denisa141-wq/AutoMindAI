from __future__ import annotations

import copy
import json
import unittest
from pathlib import Path

from tools.validate_dependency_catalog import validate_catalog


ROOT = Path(__file__).resolve().parents[1]


class DependencyCatalogTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.catalog = json.loads(
            (ROOT / "assets" / "dependency_catalog.v1.json").read_text(encoding="utf-8")
        )

    def test_checked_in_catalog_is_valid(self) -> None:
        self.assertEqual(validate_catalog(self.catalog), [])

    def test_release_resolver_platforms_match_declared_platforms(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        onnx = next(item for item in catalog["packages"] if item["id"] == "onnxruntime")
        onnx["platforms"].append("android")
        self.assertTrue(any("must exactly match release_resolver.asset_patterns" in error
                            for error in validate_catalog(catalog)))

    def test_malformed_platforms_fail_validation_without_exception(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        onnx = next(item for item in catalog["packages"] if item["id"] == "onnxruntime")
        onnx["platforms"] = [{"unexpected": "value"}]
        errors = validate_catalog(catalog)
        self.assertTrue(any("unsupported platform" in error for error in errors))
        self.assertTrue(any("must exactly match release_resolver.asset_patterns" in error
                            for error in errors))

    def test_rejects_non_https_source(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"][0]["source"] = "http://example.invalid/package"
        self.assertTrue(any("must use HTTPS" in error for error in validate_catalog(catalog)))

    def test_rejects_unlisted_source_host(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"][0]["source"] = "https://attacker.invalid/package"
        self.assertTrue(any("allowlisted" in error for error in validate_catalog(catalog)))

    def test_rejects_shortcuts_and_startup_entries(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"][0]["desktop_shortcut"] = True
        catalog["packages"][0]["startup"] = True
        errors = validate_catalog(catalog)
        self.assertTrue(any("desktop_shortcut" in error for error in errors))
        self.assertTrue(any("startup" in error for error in errors))

    def test_rejects_application_desktop_shortcut(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["security_policy"]["create_automindai_desktop_shortcut"] = True
        self.assertTrue(any("create_automindai_desktop_shortcut" in error for error in validate_catalog(catalog)))

    def test_rejects_missing_hash_requirement(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["security_policy"]["require_sha256"] = False
        self.assertTrue(any("require_sha256" in error for error in validate_catalog(catalog)))

    def test_rejects_duplicate_package_ids(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"].append(copy.deepcopy(catalog["packages"][0]))
        self.assertTrue(any("duplicate package id" in error for error in validate_catalog(catalog)))

    def test_malformed_url_fails_closed_without_exception(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"][0]["source"] = "https://[invalid-ipv6/"
        self.assertTrue(validate_catalog(catalog))

    def test_rejects_credentials_in_source_url(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"][0]["source"] = "https://user:pass@www.qt.io/download"
        self.assertTrue(any("credentials" in error for error in validate_catalog(catalog)))

    def test_rejects_non_string_platform_entries(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"][0]["platforms"] = [{"platform": "windows"}]
        self.assertTrue(any("unsupported platform" in error for error in validate_catalog(catalog)))

    def test_qwen_model_source_is_pinned_and_validated(self) -> None:
        qwen = next(package for package in self.catalog["packages"] if package["id"] == "qwen3_tts")
        self.assertEqual(qwen["model_id"], "Qwen/Qwen3-TTS-12Hz-1.7B-CustomVoice")
        catalog = copy.deepcopy(self.catalog)
        qwen_copy = next(package for package in catalog["packages"] if package["id"] == "qwen3_tts")
        qwen_copy["model_source"] = "https://attacker.invalid/model"
        self.assertTrue(any("model_source host" in error for error in validate_catalog(catalog)))

    def test_rejects_unallowlisted_resolver_metadata_host(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        package = next(item for item in catalog["packages"] if item["id"] == "faster_whisper")
        package["resolver"]["metadata_url"] = "https://attacker.invalid/pypi.json"
        self.assertTrue(any("resolver.metadata_url host" in error for error in validate_catalog(catalog)))

    def test_rejects_non_https_resolver_metadata(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        package = next(item for item in catalog["packages"] if item["id"] == "faster_whisper")
        package["resolver"]["metadata_url"] = "http://pypi.org/pypi/faster-whisper/json"
        self.assertTrue(any("resolver.metadata_url must use HTTPS" in error for error in validate_catalog(catalog)))


    def test_rejects_nonstandard_source_port(self) -> None:
        catalog = copy.deepcopy(self.catalog)
        catalog["packages"][0]["source"] = "https://www.qt.io:444/download"
        self.assertTrue(any("default HTTPS port" in error for error in validate_catalog(catalog)))

    def test_rejects_model_source_credentials_fragment_and_port(self) -> None:
        for url in (
            "https://user:pass@huggingface.co/Qwen/model",
            "https://huggingface.co/Qwen/model#fragment",
            "https://huggingface.co:444/Qwen/model",
        ):
            with self.subTest(url=url):
                catalog = copy.deepcopy(self.catalog)
                qwen = next(item for item in catalog["packages"] if item["id"] == "qwen3_tts")
                qwen["model_source"] = url
                self.assertTrue(validate_catalog(catalog))

    def test_rejects_resolver_metadata_fragment_and_port(self) -> None:
        for url in (
            "https://pypi.org/pypi/faster-whisper/json#fragment",
            "https://pypi.org:444/pypi/faster-whisper/json",
        ):
            with self.subTest(url=url):
                catalog = copy.deepcopy(self.catalog)
                package = next(item for item in catalog["packages"] if item["id"] == "faster_whisper")
                package["resolver"]["metadata_url"] = url
                self.assertTrue(validate_catalog(catalog))

if __name__ == "__main__":
    unittest.main()

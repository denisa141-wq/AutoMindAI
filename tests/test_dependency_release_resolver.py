from __future__ import annotations

import hashlib
import unittest

from packaging.tags import Tag

from tools.dependency_release_resolver import (
    ResolutionError,
    _validate_https_url,
    resolve_pypi_document,
)


def wheel(filename: str, version: str, url: str, *, yanked: bool = False,
          requires_python: str = ">=3.9") -> dict:
    return {
        "filename": filename,
        "packagetype": "bdist_wheel",
        "url": url,
        "yanked": yanked,
        "requires_python": requires_python,
        "digests": {"sha256": hashlib.sha256(filename.encode()).hexdigest()},
    }


class PyPIReleaseResolverTests(unittest.TestCase):
    def setUp(self) -> None:
        self.package = {
            "id": "sample_package",
            "resolver": {"type": "pypi_json", "distribution": "sample-package"},
            "allowed_hosts": ["files.pythonhosted.org"],
        }

    def test_selects_newest_compatible_stable_wheel(self) -> None:
        document = {
            "releases": {
                "1.0.0": [wheel(
                    "sample_package-1.0.0-py3-none-any.whl", "1.0.0",
                    "https://files.pythonhosted.org/packages/sample-1.whl"
                )],
                "1.1.0": [wheel(
                    "sample_package-1.1.0-cp312-cp312-win_amd64.whl", "1.1.0",
                    "https://files.pythonhosted.org/packages/sample-2.whl"
                )],
                "2.0.0rc1": [wheel(
                    "sample_package-2.0.0rc1-py3-none-any.whl", "2.0.0rc1",
                    "https://files.pythonhosted.org/packages/sample-rc.whl"
                )],
            }
        }
        result = resolve_pypi_document(
            self.package, document, {Tag("py3", "none", "any")}
        )
        self.assertEqual(result.version, "1.0.0")
        self.assertEqual(result.source_host, "files.pythonhosted.org")
        self.assertEqual(len(result.sha256), 64)

    def test_prefers_best_matching_python_abi_tag(self) -> None:
        document = {"releases": {"1.0.0": [
            wheel(
                "sample_package-1.0.0-py3-none-any.whl", "1.0.0",
                "https://files.pythonhosted.org/universal.whl"
            ),
            wheel(
                "sample_package-1.0.0-cp312-cp312-win_amd64.whl", "1.0.0",
                "https://files.pythonhosted.org/cp312.whl"
            ),
        ]}}
        result = resolve_pypi_document(
            self.package, document,
            [Tag("cp312", "cp312", "win_amd64"), Tag("py3", "none", "any")]
        )
        self.assertEqual(result.filename, "sample_package-1.0.0-cp312-cp312-win_amd64.whl")

    def test_rejects_yanked_wheel(self) -> None:
        document = {"releases": {"1.0.0": [wheel(
            "sample_package-1.0.0-py3-none-any.whl", "1.0.0",
            "https://files.pythonhosted.org/sample.whl", yanked=True
        )]}}
        with self.assertRaises(ResolutionError):
            resolve_pypi_document(self.package, document, {Tag("py3", "none", "any")})

    def test_rejects_sdist_only_release(self) -> None:
        document = {"releases": {"1.0.0": [{
            "filename": "sample_package-1.0.0.tar.gz",
            "packagetype": "sdist",
            "url": "https://files.pythonhosted.org/sample.tar.gz",
            "digests": {"sha256": "a" * 64},
        }]}}
        with self.assertRaises(ResolutionError):
            resolve_pypi_document(self.package, document, {Tag("py3", "none", "any")})

    def test_rejects_artifact_from_unlisted_host(self) -> None:
        document = {"releases": {"1.0.0": [wheel(
            "sample_package-1.0.0-py3-none-any.whl", "1.0.0",
            "https://attacker.invalid/sample.whl"
        )]}}
        with self.assertRaises(ResolutionError):
            resolve_pypi_document(self.package, document, {Tag("py3", "none", "any")})

    def test_rejects_malformed_digest(self) -> None:
        item = wheel(
            "sample_package-1.0.0-py3-none-any.whl", "1.0.0",
            "https://files.pythonhosted.org/sample.whl"
        )
        item["digests"]["sha256"] = "bad"
        with self.assertRaises(ResolutionError):
            resolve_pypi_document(
                self.package, {"releases": {"1.0.0": [item]}},
                {Tag("py3", "none", "any")}
            )

    def test_rejects_prerelease_only(self) -> None:
        document = {"releases": {"1.0.0rc1": [wheel(
            "sample_package-1.0.0rc1-py3-none-any.whl", "1.0.0rc1",
            "https://files.pythonhosted.org/sample.whl"
        )]}}
        with self.assertRaises(ResolutionError):
            resolve_pypi_document(self.package, document, {Tag("py3", "none", "any")})

    def test_rejects_missing_yanked_metadata(self) -> None:
        item = wheel(
            "sample_package-1.0.0-py3-none-any.whl", "1.0.0",
            "https://files.pythonhosted.org/sample.whl"
        )
        del item["yanked"]
        with self.assertRaises(ResolutionError):
            resolve_pypi_document(
                self.package, {"releases": {"1.0.0": [item]}},
                {Tag("py3", "none", "any")}
            )

    def test_rejects_invalid_allowlist_type(self) -> None:
        with self.assertRaises(ResolutionError):
            _validate_https_url("https://files.pythonhosted.org/sample.whl", None)

    def test_redirect_handler_rejects_nonstandard_and_malformed_ports(self) -> None:
        from email.message import Message
        from urllib.request import Request
        from tools.dependency_release_resolver import AllowlistedRedirectHandler

        handler = AllowlistedRedirectHandler({"files.pythonhosted.org"})
        request = Request("https://files.pythonhosted.org/start")
        headers = Message()
        for target in (
            "https://files.pythonhosted.org:8443/file.whl",
            "https://files.pythonhosted.org:invalid/file.whl",
            "http://files.pythonhosted.org/file.whl",
            "https://user@files.pythonhosted.org/file.whl",
        ):
            with self.subTest(target=target), self.assertRaises(ResolutionError):
                handler.redirect_request(request, None, 302, "Found", headers, target)

    def test_redirect_handler_accepts_default_https_port(self) -> None:
        from email.message import Message
        from urllib.request import Request
        from tools.dependency_release_resolver import AllowlistedRedirectHandler

        handler = AllowlistedRedirectHandler({"files.pythonhosted.org"})
        request = Request("https://files.pythonhosted.org/start")
        redirected = handler.redirect_request(
            request, None, 302, "Found", Message(),
            "https://files.pythonhosted.org:443/file.whl",
        )
        self.assertIsNotNone(redirected)
        self.assertEqual(redirected.full_url, "https://files.pythonhosted.org:443/file.whl")

    def test_rejects_non_https_or_credentials(self) -> None:
        with self.assertRaises(ResolutionError):
            _validate_https_url("http://files.pythonhosted.org/sample.whl",
                                ["files.pythonhosted.org"])
        with self.assertRaises(ResolutionError):
            _validate_https_url("https://user:pass@files.pythonhosted.org/sample.whl",
                                ["files.pythonhosted.org"])
        with self.assertRaises(ResolutionError):
            _validate_https_url("https://files.pythonhosted.org:8443/sample.whl",
                                ["files.pythonhosted.org"])


if __name__ == "__main__":
    unittest.main()

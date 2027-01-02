"""Static regression checks for the pinned AutoMindAI Android build contract."""
from pathlib import Path
import hashlib
import unittest

ROOT = Path(__file__).resolve().parents[1]


class AndroidBuildContractTests(unittest.TestCase):
    def test_android_apk_workflow_runs_for_every_main_commit(self):
        workflow = (ROOT / ".github/workflows/android-apk.yml").read_text(encoding="utf-8")
        self.assertIn("  push:\n    branches: [main]", workflow)
        push_section = workflow.split("  workflow_dispatch:", 1)[0]
        self.assertNotIn("    paths:", push_section)

    def test_api_37_minor_level_is_explicit(self):
        gradle = (ROOT / "android/app/build.gradle.kts").read_text(encoding="utf-8")
        self.assertIn("compileSdk {", gradle)
        self.assertIn("version = release(37)", gradle)
        self.assertIn("minorApiLevel = 0", gradle)
        self.assertNotIn("compileSdk = 37", gradle)

    def test_native_toolchain_versions_match_ci(self):
        gradle = (ROOT / "android/app/build.gradle.kts").read_text(encoding="utf-8")
        self.assertIn('ndkVersion = "27.2.12479018"', gradle)
        self.assertIn('version = "3.22.1"', gradle)
        for workflow in (
            ".github/workflows/android-apk.yml",
            ".github/workflows/android-instrumentation.yml",
            ".github/workflows/ci.yml",
        ):
            text = (ROOT / workflow).read_text(encoding="utf-8")
            self.assertIn('"ndk;27.2.12479018"', text, workflow)
            self.assertIn('"cmake;3.22.1"', text, workflow)

    def test_api_37_sdk_package_is_consistent_across_ci(self):
        for workflow in (
            ".github/workflows/android-apk.yml",
            ".github/workflows/android-instrumentation.yml",
            ".github/workflows/ci.yml",
        ):
            text = (ROOT / workflow).read_text(encoding="utf-8")
            self.assertIn('"platforms;android-37.0"', text, workflow)
            self.assertNotIn('"platforms;android-37"', text, workflow)

    def test_gradle_wrapper_distribution_and_jar_are_checksum_pinned(self):
        properties = (ROOT / "android/gradle/wrapper/gradle-wrapper.properties").read_text(encoding="utf-8")
        self.assertIn("distributionUrl=https\\://services.gradle.org/distributions/gradle-9.9.4-bin.zip", properties)
        self.assertIn(
            "distributionSha256Sum=b2e9488498a2495d12f499d55c9a16fc48b1961ef051d384e13276e333de9f9b",
            properties,
        )
        wrapper_jar = ROOT / "android/gradle/wrapper/gradle-wrapper.jar"
        self.assertEqual(
            hashlib.sha256(wrapper_jar.read_bytes()).hexdigest(),
            "621008afc4f5d59357fcf06ffa644dd5aade5e091bdc363742710445f73cdaf8",
        )

    def test_gradle_wrapper_is_executable_on_unix(self):
        wrapper = ROOT / "android/gradlew"
        self.assertTrue(wrapper.is_file())
        if __import__("os").name != "nt":
            self.assertTrue(__import__("os").access(wrapper, __import__("os").X_OK))


if __name__ == "__main__":
    unittest.main()

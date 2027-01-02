"""Static regression checks for the pinned AutoMindAI Android build contract."""
from pathlib import Path
import hashlib
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class AndroidBuildContractTests(unittest.TestCase):
    def test_android_apk_workflow_runs_for_every_main_commit(self):
        workflow = (ROOT / ".github/workflows/android-apk.yml").read_text(encoding="utf-8")
        self.assertIn("  push:\n    branches: [main]", workflow)
        push_section = workflow.split("  workflow_dispatch:", 1)[0]
        self.assertNotIn("    paths:", push_section)

    def test_verified_builder_requires_and_verifies_a_persistent_signer(self):
        builder = (ROOT / "tools/build_android_verified.sh").read_text(encoding="utf-8")
        self.assertIn("AUTOMINDAI_ANDROID_KEYSTORE_FILE", builder)
        self.assertIn("AUTOMINDAI_ANDROID_KEY_ALIAS", builder)
        self.assertIn('verify --verbose --print-certs "$SOURCE_APK"', builder)
        self.assertIn('Signer certificate SHA-256: $ACTUAL_SIGNER_SHA256', builder)
        self.assertIn('if [[ "$STABLE_SIGNING_CONFIGURED" == "1" && "$ACTUAL_SIGNER_SHA256" != "$EXPECTED_SIGNER_SHA256" ]]; then', builder)


    def test_apksigner_certificate_parser_accepts_old_and_build_tools_37_output(self):
        builder = (ROOT / "tools/build_android_verified.sh").read_text(encoding="utf-8")
        self.assertIn("V[0-9]+ Signer:", builder)
        self.assertIn("Signer #[0-9]+", builder)
        pattern = re.compile(
            r"^(?:Signer #[0-9]+ |V[0-9]+ Signer: )certificate SHA-256 digest:\s*(.*)$"
        )
        expected = "f125bfe8830ddcce75dbae38ed8f78170252c54b012b3787e17c309c058a4386"
        for line in (
            "Signer #1 certificate SHA-256 digest: " + expected,
            "V2 Signer: certificate SHA-256 digest: " + expected.upper(),
        ):
            match = pattern.match(line)
            self.assertIsNotNone(match, line)
            self.assertEqual(match.group(1).replace(":", "").lower(), expected)

    def test_validation_build_can_use_debug_signing_but_release_build_fails_closed(self):
        builder = (ROOT / "tools/build_android_verified.sh").read_text(encoding="utf-8")
        self.assertIn('STABLE_SIGNING_REQUIRED="${AUTOMINDAI_REQUIRE_STABLE_SIGNING:-0}"', builder)
        self.assertIn('STABLE_SIGNING_CONFIGURED=0', builder)
        self.assertIn('Persistent signer not supplied; continuing with validation-only Android debug signing.', builder)
        self.assertIn('if [[ "$STABLE_SIGNING_REQUIRED" == "1" ]]', builder)
        self.assertIn('distributable Android builds require GitHub secret AUTOMINDAI_ANDROID_SIGNING_JSON', builder)
        self.assertIn('if [[ "$STABLE_SIGNING_CONFIGURED" == "1" && "$ACTUAL_SIGNER_SHA256" != "$EXPECTED_SIGNER_SHA256" ]]', builder)

    def test_ci_debug_and_release_variants_use_the_same_stable_signer(self):
        gradle = (ROOT / "android/app/build.gradle.kts").read_text(encoding="utf-8")
        self.assertIn('create("autoMindAiStable")', gradle)
        self.assertIn('getByName("debug")', gradle)
        self.assertIn('getByName("release")', gradle)
        self.assertIn('signingConfig = signingConfigs.getByName("autoMindAiStable")', gradle)

    def test_android_workflow_loads_signing_key_from_one_actions_secret(self):
        workflow = (ROOT / ".github/workflows/android-apk.yml").read_text(encoding="utf-8")
        self.assertIn("Prepare persistent Android APK signing key", workflow)
        self.assertIn("secrets.AUTOMINDAI_ANDROID_SIGNING_JSON", workflow)
        self.assertIn("AUTOMINDAI_REQUIRE_STABLE_SIGNING", workflow)
        self.assertIn('Signer certificate SHA-256:', workflow)

    def test_missing_stable_signing_secret_allows_validation_but_blocks_public_release(self):
        workflow = (ROOT / ".github/workflows/android-apk.yml").read_text(encoding="utf-8")
        self.assertIn("stable_signing: ${{ steps.signing.outputs.stable_signing || steps.signing_fallback.outputs.stable_signing }}", workflow)
        self.assertIn("AUTOMINDAI_HAS_STABLE_SIGNING: ${{ secrets.AUTOMINDAI_ANDROID_SIGNING_JSON != '' }}", workflow)
        self.assertIn("if: env.AUTOMINDAI_HAS_STABLE_SIGNING == 'true'", workflow)
        self.assertIn("if: env.AUTOMINDAI_HAS_STABLE_SIGNING == 'false'", workflow)
        self.assertIn('echo "stable_signing=false" >> "$GITHUB_OUTPUT"', workflow)
        self.assertIn("needs.build.outputs.stable_signing == 'true'", workflow)
        self.assertIn("id: signing_fallback", workflow)
        self.assertIn("validation-only APK", workflow)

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




#!/usr/bin/env bash
# Build exactly the current origin/main commit and publish only the artifact
# produced and verified by this invocation.
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
cd "$ROOT"
GUARD="$ROOT/tools/verify_android_main_revision.sh"
[[ -f "$GUARD" ]] || { echo "ERROR: missing Android main-revision guard: $GUARD" >&2; exit 2; }

# The guard fetches origin/main before checking HEAD, branch, expected SHA and cleanliness.
FULL_REVISION="$(bash "$GUARD")"
SHORT_REVISION="${FULL_REVISION:0:12}"
BASE_VERSION="$(sed -n 's/^val autoMindAiVersionName = "\([^"]*\)"/\1/p' android/app/build.gradle.kts)"
[[ -n "$BASE_VERSION" ]] || { echo "ERROR: could not read app version from android/app/build.gradle.kts." >&2; exit 2; }
VERSION_CODE="$(git rev-list --count "$FULL_REVISION")"
VERSION_NAME="${BASE_VERSION}+${SHORT_REVISION}"

SIGNING_KEYSTORE_FILE="${AUTOMINDAI_ANDROID_KEYSTORE_FILE:-}"
SIGNING_KEYSTORE_PASSWORD="${AUTOMINDAI_ANDROID_KEYSTORE_PASSWORD:-}"
SIGNING_KEY_ALIAS="${AUTOMINDAI_ANDROID_KEY_ALIAS:-}"
SIGNING_KEY_PASSWORD="${AUTOMINDAI_ANDROID_KEY_PASSWORD:-}"
SIGNING_KEYSTORE_TYPE="${AUTOMINDAI_ANDROID_KEYSTORE_TYPE:-PKCS12}"
STABLE_SIGNING_REQUIRED="${AUTOMINDAI_REQUIRE_STABLE_SIGNING:-0}"
STABLE_SIGNING_CONFIGURED=0
EXPECTED_SIGNER_SHA256=""

case "$STABLE_SIGNING_REQUIRED" in
  0|1) ;;
  *) echo "ERROR: AUTOMINDAI_REQUIRE_STABLE_SIGNING must be 0 or 1." >&2; exit 2 ;;
esac

SIGNING_VALUES_PRESENT=0
for value in "$SIGNING_KEYSTORE_FILE" "$SIGNING_KEYSTORE_PASSWORD" "$SIGNING_KEY_ALIAS" "$SIGNING_KEY_PASSWORD"; do
  [[ -z "$value" ]] || SIGNING_VALUES_PRESENT=1
done

if [[ "$SIGNING_VALUES_PRESENT" == "1" || "$STABLE_SIGNING_REQUIRED" == "1" ]]; then
  for required in SIGNING_KEYSTORE_FILE SIGNING_KEYSTORE_PASSWORD SIGNING_KEY_ALIAS SIGNING_KEY_PASSWORD; do
    [[ -n "${!required}" ]] || {
      if [[ "$STABLE_SIGNING_REQUIRED" == "1" ]]; then
        echo "ERROR: distributable Android builds require GitHub secret AUTOMINDAI_ANDROID_SIGNING_JSON." >&2
      else
        echo "ERROR: persistent Android signing configuration is incomplete." >&2
      fi
      exit 2
    }
  done
  [[ -s "$SIGNING_KEYSTORE_FILE" ]] || {
    echo "ERROR: persistent Android signing keystore is missing or empty." >&2
    exit 2
  }
  command -v keytool >/dev/null 2>&1 || { echo "ERROR: JDK keytool is required to verify the signer." >&2; exit 2; }
  EXPECTED_SIGNER_SHA256="$(keytool -exportcert -alias "$SIGNING_KEY_ALIAS" -keystore "$SIGNING_KEYSTORE_FILE" -storetype "$SIGNING_KEYSTORE_TYPE" -storepass "$SIGNING_KEYSTORE_PASSWORD" 2>/dev/null | sha256sum | awk '{print $1}')"
  [[ "$EXPECTED_SIGNER_SHA256" =~ ^[0-9a-f]{64}$ ]] || {
    echo "ERROR: could not read the expected SHA-256 fingerprint from the signing keystore." >&2
    exit 2
  }
  STABLE_SIGNING_CONFIGURED=1
else
  echo "Persistent signer not supplied; continuing with validation-only Android debug signing."
fi

# Fetch the exact upstream GGUF outside the checkout so the source tree stays clean.
# The APK build will package it as an asset; Android installs it into private storage
# only after independently checking the same pinned byte length and SHA-256.
MODEL_ASSET_ROOT="${RUNNER_TEMP:-${TMPDIR:-/tmp}}/automindai-model-assets-${FULL_REVISION}"
MODEL_ASSET_DIR="$MODEL_ASSET_ROOT"
BADGING=""
MANIFEST_DUMP=""
cleanup() {
  [[ -z "$BADGING" ]] || rm -f "$BADGING"
  [[ -z "$MANIFEST_DUMP" ]] || rm -f "$MANIFEST_DUMP"
  [[ -z "$MODEL_ASSET_ROOT" ]] || rm -rf "$MODEL_ASSET_ROOT"
}
# Install cleanup before downloading the large model or checking the SDK.
trap cleanup EXIT
MODEL_FILE="qwen3-0.6b-q8_0.gguf"
MODEL_URL="https://huggingface.co/Qwen/Qwen3-0.6B-GGUF/resolve/23749fefcc72300e3a2ad315e1317431b06b590a/Qwen3-0.6B-Q8_0.gguf?download=true"
MODEL_BYTES="639446688"
MODEL_SHA256="9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031"
mkdir -p "$MODEL_ASSET_DIR/models"
MODEL_PATH="$MODEL_ASSET_DIR/models/$MODEL_FILE"
if [[ ! -s "$MODEL_PATH" ]] || [[ "$(stat -c '%s' "$MODEL_PATH" 2>/dev/null || stat -f '%z' "$MODEL_PATH")" != "$MODEL_BYTES" ]] || [[ "$(sha256sum "$MODEL_PATH" | awk '{print $1}')" != "$MODEL_SHA256" ]]; then
  rm -f "$MODEL_PATH"
  curl --fail --location --retry 3 --retry-delay 2 "$MODEL_URL" --output "$MODEL_PATH"
fi
ACTUAL_MODEL_BYTES="$(stat -c '%s' "$MODEL_PATH" 2>/dev/null || stat -f '%z' "$MODEL_PATH")"
ACTUAL_MODEL_SHA256="$(sha256sum "$MODEL_PATH" | awk '{print $1}')"
[[ "$ACTUAL_MODEL_BYTES" == "$MODEL_BYTES" && "$ACTUAL_MODEL_SHA256" == "$MODEL_SHA256" ]] || {
  echo "ERROR: downloaded Qwen GGUF does not match the pinned size and SHA-256." >&2
  exit 1
}
export AUTOMINDAI_MODEL_ASSET_DIR="$MODEL_ASSET_DIR"

ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
if [[ -z "$ANDROID_HOME" ]]; then
  echo "ERROR: set ANDROID_HOME or ANDROID_SDK_ROOT." >&2
  exit 2
fi
export ANDROID_HOME ANDROID_SDK_ROOT="$ANDROID_HOME"

AAPT="$ANDROID_HOME/build-tools/37.0.0/aapt"
APKSIGNER="$ANDROID_HOME/build-tools/37.0.0/apksigner"
ZIPALIGN="$ANDROID_HOME/build-tools/37.0.0/zipalign"
for tool in "$AAPT" "$APKSIGNER" "$ZIPALIGN"; do
  [[ -x "$tool" ]] || { echo "ERROR: missing Android SDK tool: $tool" >&2; exit 2; }
done

DEST_DIR="$ROOT/android/app/build/verified"
mkdir -p "$DEST_DIR"
# Never leave a prior verified APK in the directory used for distribution.
find "$DEST_DIR" -maxdepth 1 -type f -name 'AutoMindAI-*.apk' -delete
rm -f "$DEST_DIR/BUILD-INFO.txt" "$DEST_DIR/BUILD-INFO.txt.tmp"

export AUTOMINDAI_SOURCE_REVISION="$FULL_REVISION"
export AUTOMINDAI_DEFER_ARTIFACT_PUBLICATION=1
"$ROOT/android/gradlew" -p "$ROOT/android" --no-daemon --no-build-cache clean \
  :app:verifyDebugApkBuild

# Gradle clean removes the whole app/build tree, including this distribution directory.
# Recreate it only after the clean build has completed.
mkdir -p "$DEST_DIR"

SOURCE_APK="$ROOT/android/app/build/outputs/apk/debug/app-debug.apk"
[[ -s "$SOURCE_APK" ]] || { echo "ERROR: Gradle did not produce the expected APK in this invocation." >&2; exit 1; }

BADGING="$(mktemp)"
MANIFEST_DUMP="$(mktemp)"
"$AAPT" dump badging "$SOURCE_APK" > "$BADGING"
EXPECTED_PACKAGE="package: name='com.automindai' versionCode='$VERSION_CODE' versionName='$VERSION_NAME'"
grep -F "$EXPECTED_PACKAGE" "$BADGING" >/dev/null || {
  echo "ERROR: APK identity does not match the current main checkout." >&2
  echo "Expected: $EXPECTED_PACKAGE" >&2
  grep '^package:' "$BADGING" >&2 || true
  exit 1
}
"$AAPT" dump xmltree "$SOURCE_APK" AndroidManifest.xml > "$MANIFEST_DUMP"
grep -F "$FULL_REVISION" "$MANIFEST_DUMP" >/dev/null || {
  echo "ERROR: APK manifest does not contain the exact full source SHA." >&2
  exit 1
}
"$ZIPALIGN" -c 4 "$SOURCE_APK"
SIGNER_OUTPUT="$("$APKSIGNER" verify --verbose --print-certs "$SOURCE_APK")"
# Build Tools 37 emits "V2 Signer: certificate SHA-256 digest" while older
# apksigner releases use "Signer #1 certificate SHA-256 digest". Accept both.
ACTUAL_SIGNER_SHA256="$(sed -nE 's/^(Signer #[0-9]+ |V[0-9]+ Signer: )certificate SHA-256 digest:[[:space:]]*//p' <<< "$SIGNER_OUTPUT" | head -n 1 | tr -d ':' | tr '[:upper:]' '[:lower:]')"
[[ "$ACTUAL_SIGNER_SHA256" =~ ^[0-9a-f]{64}$ ]] || {
  echo "ERROR: APK signing certificate fingerprint could not be read." >&2
  exit 1
}
if [[ "$STABLE_SIGNING_CONFIGURED" == "1" && "$ACTUAL_SIGNER_SHA256" != "$EXPECTED_SIGNER_SHA256" ]]; then
  echo "ERROR: APK signing certificate does not match the persistent release key." >&2
  echo "Expected certificate SHA-256: $EXPECTED_SIGNER_SHA256" >&2
  echo "Actual certificate SHA-256:   $ACTUAL_SIGNER_SHA256" >&2
  exit 1
fi

# Inspect the actual APK payload, not just the build input directory.
EMBEDDED_MODEL_CHECK="$(unzip -p "$SOURCE_APK" "assets/models/$MODEL_FILE" | sha256sum)"
EMBEDDED_MODEL_SHA256="$(awk '{print $1}' <<< "$EMBEDDED_MODEL_CHECK")"
EMBEDDED_MODEL_BYTES="$(unzip -l "$SOURCE_APK" "assets/models/$MODEL_FILE" | awk -v name="assets/models/$MODEL_FILE" '$4 == name {print $1}')"
[[ "$EMBEDDED_MODEL_BYTES" == "$MODEL_BYTES" && "$EMBEDDED_MODEL_SHA256" == "$MODEL_SHA256" ]] || {
  echo "ERROR: APK does not contain the exact pinned Qwen GGUF payload." >&2
  echo "Embedded size: $EMBEDDED_MODEL_BYTES; SHA-256: $EMBEDDED_MODEL_SHA256" >&2
  exit 1
}

TEST_SUMMARY="$(python3 - "$ROOT/android/app/build/test-results/testDebugUnitTest" <<'PYTEST'
import glob, sys, xml.etree.ElementTree as ET
files = sorted(glob.glob(sys.argv[1] + '/TEST-*.xml'))
if not files:
    raise SystemExit('No JUnit XML test reports found')
roots = [ET.parse(path).getroot() for path in files]
values = {key: sum(int(root.get(key, 0)) for root in roots)
          for key in ('tests', 'failures', 'errors', 'skipped')}
if values['failures'] or values['errors']:
    raise SystemExit(f"Unit tests failed: {values}")
print('tests={tests} failures={failures} errors={errors} skipped={skipped}'.format(**values))
PYTEST
)"
LINT_REPORT="$ROOT/android/app/build/reports/lint-results-debug.sarif"
[[ -s "$LINT_REPORT" ]] || { echo "ERROR: lintDebug did not produce its SARIF report." >&2; exit 1; }
LINT_RESULT="passed"

# Check the remote one more time after compilation and all tests, before making
# the artifact visible in either the local verified directory or the registry.
AFTER_BUILD_SHA="$(bash "$GUARD")"
if [[ "$AFTER_BUILD_SHA" != "$FULL_REVISION" ]]; then
  echo "ERROR: origin/main changed during the build; the APK will not be published." >&2
  echo "built from:   $FULL_REVISION" >&2
  echo "current main: $AFTER_BUILD_SHA" >&2
  exit 3
fi

SOURCE_SHA256="$(sha256sum "$SOURCE_APK" | awk '{print $1}')"
ARTIFACT_NAME="AutoMindAI-$VERSION_NAME-$VERSION_CODE.apk"
ARTIFACT="$DEST_DIR/$ARTIFACT_NAME"
install -m 0644 "$SOURCE_APK" "$ARTIFACT"
ARTIFACT_SHA256="$(sha256sum "$ARTIFACT" | awk '{print $1}')"
if [[ "$SOURCE_SHA256" != "$ARTIFACT_SHA256" ]]; then
  rm -f "$ARTIFACT"
  echo "ERROR: copied APK SHA-256 differs from the APK produced by this invocation." >&2
  exit 1
fi

# Last freshness gate is immediately before registry publication.
PUBLISH_SHA="$(bash "$GUARD")"
if [[ "$PUBLISH_SHA" != "$FULL_REVISION" ]]; then
  rm -f "$ARTIFACT"
  echo "ERROR: origin/main changed before artifact publication; refusing to publish this APK." >&2
  exit 3
fi

REGISTRY_DIR="${AUTOMINDAI_ARTIFACT_REGISTRY_DIR:-$HOME/.local/share/automindai/build-artifacts}"
BUILD_TICKET_JSON="$(python3 "$ROOT/tools/artifact_registry.py" --registry-dir "$REGISTRY_DIR" begin-build \
  --platform android --version "$VERSION_NAME" --channel debug-apk --source-revision "$FULL_REVISION")"
BUILD_ID="$(python3 -c 'import json,sys; print(json.load(sys.stdin)["build_id"])' <<< "$BUILD_TICKET_JSON")"
if ! python3 "$ROOT/tools/artifact_registry.py" --registry-dir "$REGISTRY_DIR" register \
  --file "$ARTIFACT" --platform android --version "$VERSION_NAME" --channel debug-apk \
  --build-id "$BUILD_ID" --source-revision "$FULL_REVISION" --validation passed; then
  python3 "$ROOT/tools/artifact_registry.py" --registry-dir "$REGISTRY_DIR" finish-build \
    --build-id "$BUILD_ID" --status failed >/dev/null || true
  rm -f "$ARTIFACT"
  echo "ERROR: verified APK could not be published to the artifact registry." >&2
  exit 1
fi

cat > "$DEST_DIR/BUILD-INFO.txt.tmp" <<EOF_INFO
AutoMindAI Android verified build
Source revision: $FULL_REVISION
Branch: $(git branch --show-current)
Application ID: com.automindai
Version name: $VERSION_NAME
Version code: $VERSION_CODE
Version code base: origin/main commit count
Artifact: $ARTIFACT
SHA-256: $ARTIFACT_SHA256
Unit tests: $TEST_SUMMARY
Lint: $LINT_RESULT
Source SHA embedded in AndroidManifest: verified
APK identity: aapt verified
APK alignment: zipalign verified
APK signature: apksigner verified
Signer certificate SHA-256: $ACTUAL_SIGNER_SHA256
Git freshness: origin/main verified before and after build
Gradle: clean + --no-build-cache + verifyDebugApkBuild
Bundled Qwen3-0.6B Q8_0: APK payload size and SHA-256 independently verified
Artifact registry build ID: $BUILD_ID
EOF_INFO
mv "$DEST_DIR/BUILD-INFO.txt.tmp" "$DEST_DIR/BUILD-INFO.txt"

if [[ -n "${GITHUB_OUTPUT:-}" ]]; then
  {
    echo "apk_path=android/app/build/verified/$ARTIFACT_NAME"
    echo "apk_name=$ARTIFACT_NAME"
    echo "source_sha=$FULL_REVISION"
    echo "apk_sha256=$ARTIFACT_SHA256"
    echo "signer_sha256=$ACTUAL_SIGNER_SHA256"
    echo "version_code=$VERSION_CODE"
  } >> "$GITHUB_OUTPUT"
fi

printf '\nVERIFIED APK: %s\n' "$ARTIFACT"
printf 'VERSION: %s (%s)\n' "$VERSION_NAME" "$VERSION_CODE"
printf 'SOURCE SHA: %s\n' "$FULL_REVISION"
printf 'SHA256: %s\n%s\n' "$ARTIFACT_SHA256" "$TEST_SUMMARY"
printf 'Lint: %s\n' "$LINT_RESULT"


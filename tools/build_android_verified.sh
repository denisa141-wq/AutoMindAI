#!/usr/bin/env bash
# Build and verify an APK from this exact, committed Git checkout.
# Never download the generic app-debug.apk from another worktree.
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
cd "$ROOT"
if [[ -n "$(git status --porcelain --untracked-files=normal)" ]]; then
  echo "ERROR: source tree is not clean. Commit or stash changes before building." >&2
  git status --short >&2
  exit 2
fi

if [[ "$(git rev-parse --is-shallow-repository)" == "true" ]]; then
  echo "ERROR: full Git history is required for a monotonic Android versionCode. Fetch with --unshallow or use a full clone." >&2
  exit 2
fi

REVISION="$(git rev-parse --short=12 HEAD)"
FULL_REVISION="$(git rev-parse HEAD)"
MAIN_REVISION="$(git rev-parse --verify 'origin/main^{commit}')"
EXPECTED_SOURCE_REVISION="${AUTOMINDAI_EXPECTED_SOURCE_REVISION:-}"
if [[ -n "$EXPECTED_SOURCE_REVISION" && "$FULL_REVISION" != "$EXPECTED_SOURCE_REVISION" ]]; then
  echo "ERROR: checkout revision does not match AUTOMINDAI_EXPECTED_SOURCE_REVISION." >&2
  echo "Expected: $EXPECTED_SOURCE_REVISION" >&2
  echo "Actual:   $FULL_REVISION" >&2
  exit 2
fi

REQUIRE_MAIN="${AUTOMINDAI_REQUIRE_MAIN:-0}"
if [[ "$REQUIRE_MAIN" != "0" && "$REQUIRE_MAIN" != "1" ]]; then
  echo "ERROR: AUTOMINDAI_REQUIRE_MAIN must be 0 or 1." >&2
  exit 2
fi
if [[ "$REQUIRE_MAIN" == "1" ]]; then
  if [[ "$FULL_REVISION" != "$MAIN_REVISION" ]]; then
    echo "ERROR: refusing to build an APK from a commit that is not origin/main." >&2
    echo "origin/main: $MAIN_REVISION" >&2
    echo "checkout:    $FULL_REVISION" >&2
    exit 2
  fi
  REMOTE_MAIN_REVISION="$(git ls-remote --exit-code origin refs/heads/main | awk 'NR == 1 {print $1}')"
  if [[ "$REMOTE_MAIN_REVISION" != "$FULL_REVISION" ]]; then
    echo "ERROR: origin/main advanced or the fetched main ref is stale; refusing this APK." >&2
    echo "remote main: $REMOTE_MAIN_REVISION" >&2
    echo "checkout:    $FULL_REVISION" >&2
    exit 2
  fi
fi
BASE_VERSION="$(sed -n 's/^val autoMindAiVersionName = "\([^"]*\)"/\1/p' android/app/build.gradle.kts)"
if [[ "$FULL_REVISION" == "$MAIN_REVISION" ]]; then
  VERSION_CODE="$(git rev-list --count HEAD)"
  VERSION_BASE="main"
else
  VERSION_CODE="$(( $(git rev-list --count origin/main) + 1 ))"
  VERSION_BASE="next-mainline"
fi
VERSION_NAME="${BASE_VERSION}+${REVISION}"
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

export AUTOMINDAI_SOURCE_REVISION="$FULL_REVISION"
"$ROOT/android/gradlew" -p "$ROOT/android" --no-daemon --no-build-cache clean \
  :app:verifyAndPublishDebugApkArtifact

if [[ "$REQUIRE_MAIN" == "1" ]]; then
  REMOTE_MAIN_AFTER_BUILD="$(git ls-remote --exit-code origin refs/heads/main | awk 'NR == 1 {print $1}')"
  if [[ "$REMOTE_MAIN_AFTER_BUILD" != "$FULL_REVISION" ]]; then
    echo "ERROR: main advanced while this APK was building; refusing to publish the artifact." >&2
    echo "remote main: $REMOTE_MAIN_AFTER_BUILD" >&2
    echo "built from:  $FULL_REVISION" >&2
    exit 3
  fi
fi

SOURCE_APK="$ROOT/android/app/build/outputs/apk/debug/app-debug.apk"
[[ -s "$SOURCE_APK" ]] || { echo "ERROR: Gradle did not produce the debug APK." >&2; exit 1; }
BADGING="$(mktemp)"
trap 'rm -f "$BADGING"' EXIT
"$AAPT" dump badging "$SOURCE_APK" > "$BADGING"
EXPECTED="package: name='com.automindai' versionCode='$VERSION_CODE' versionName='$VERSION_NAME'"
grep -F "$EXPECTED" "$BADGING" >/dev/null || {
  echo "ERROR: APK identity does not match this checkout." >&2
  echo "Expected: $EXPECTED" >&2
  grep '^package:' "$BADGING" >&2 || true
  exit 1
}
"$ZIPALIGN" -c 4 "$SOURCE_APK"
"$APKSIGNER" verify --verbose "$SOURCE_APK"

DEST_DIR="$ROOT/android/app/build/verified"
mkdir -p "$DEST_DIR"
ARTIFACT="$DEST_DIR/AutoMindAI-${VERSION_NAME}-${VERSION_CODE}.apk"
cp "$SOURCE_APK" "$ARTIFACT"
SHA256="$(sha256sum "$ARTIFACT" | awk '{print $1}')"
TEST_SUMMARY="$(python3 - "$ROOT/android/app/build/test-results/testDebugUnitTest" <<'PYTEST'
import glob, sys, xml.etree.ElementTree as ET
files = glob.glob(sys.argv[1] + '/TEST-*.xml')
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
cat > "$DEST_DIR/BUILD-INFO.txt" <<EOF
AutoMindAI Android verified build
Source root: $ROOT
Source revision: $FULL_REVISION
Branch: $(git branch --show-current)
Application ID: com.automindai
Version name: $VERSION_NAME
Version code: $VERSION_CODE
Version code base: $VERSION_BASE
Artifact: $ARTIFACT
SHA-256: $SHA256
Unit tests: $TEST_SUMMARY
Validation: Gradle clean + --no-build-cache verifyAndPublishDebugApkArtifact (unit tests + assembleDebug + lintDebug); aapt identity; zipalign; apksigner
EOF
printf '
VERIFIED APK: %s
' "$ARTIFACT"
printf 'VERSION: %s (%s)
SHA256: %s
%s
' "$VERSION_NAME" "$VERSION_CODE" "$SHA256" "$TEST_SUMMARY"

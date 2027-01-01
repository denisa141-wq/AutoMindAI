#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ANDROID_DIR="$ROOT/android"
JNI_LIBS="$ANDROID_DIR/app/src/main/jniLibs"
SDK_ROOT="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"

for tool in cargo java; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "Required tool not found: $tool" >&2
    exit 2
  fi
done
if ! cargo ndk --version >/dev/null 2>&1; then
  echo "cargo-ndk is required (install with: cargo install cargo-ndk --locked)" >&2
  exit 2
fi
if [[ -z "$SDK_ROOT" ]]; then
  echo "Set ANDROID_HOME or ANDROID_SDK_ROOT to the installed Android SDK." >&2
  exit 2
fi
if [[ -z "${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-}}" ]]; then
  echo "Set ANDROID_NDK_ROOT or ANDROID_NDK_HOME to the installed Android NDK." >&2
  exit 2
fi

cd "$ROOT/tools/bevy-mhr-preview"
cargo ndk -t arm64-v8a -P 26 -o "$JNI_LIBS" build --release --lib

NDK_ROOT="${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-}}"
LLVM_STRIP="$NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
if [[ ! -x "$LLVM_STRIP" ]]; then
  echo "Android NDK llvm-strip not found: $LLVM_STRIP" >&2
  exit 2
fi
"$LLVM_STRIP" --strip-unneeded \
  "$JNI_LIBS/arm64-v8a/libautomindai_bevy_mhr_preview.so"

cd "$ANDROID_DIR"
./gradlew :app:assembleDebug --no-daemon --max-workers=1

APK="$ANDROID_DIR/app/build/outputs/apk/debug/app-debug.apk"
test -s "$APK"
APKSIGNER="$(find "$SDK_ROOT/build-tools" -mindepth 2 -maxdepth 2 -type f -name apksigner -print | sort -V | tail -1)"
if [[ -n "$APKSIGNER" ]]; then
  "$APKSIGNER" verify "$APK"
fi
sha256sum "$APK"
printf 'APK: %s\n' "$APK"

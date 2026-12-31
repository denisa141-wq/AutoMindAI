# AutoMindAI Android 0.4.0 — Stage 21 JNI Defensive Validation

Date: 2026-12-30
Base: Stage19 working tree plus Stage20 audit findings.

## Changes

- Added a reusable host-only JNI defensive smoke harness under `tools/validation/jni/`.
- Added `tools/validation/run_jni_defensive_smoke.sh` to compile and execute the harness against a supplied `libautomindai_native.so`.
- No Android application runtime source, public interfaces, model policy, federation transport, or UI code was changed.

## Validation

- Host JNI C++ translation unit syntax check with `-Wall -Wextra -Wpedantic`: passed.
- Reused Stage19 host-built `libautomindai_native.so` and ran the new harness: passed.
- Verified native version response, generation rejection without a loaded model, empty prompt rejection, invalid token limit rejection, empty/missing model path rejection, invalid GGUF header rejection, and idempotent unload.
- Expected native log line for invalid GGUF input was observed. This is the intended rejection path.

## Inconclusive / not passed

- A separate ASan/UBSan full rebuild was attempted but exceeded the execution time limit while compiling vendored llama.cpp. It is not counted as a pass and produced no runtime sanitizer result.
- The harness does not load a real GGUF model and does not test inference, memory behavior, Android ARM64, Android JNI loading, or device lifecycle.
- Android SDK/NDK and a complete Gradle distribution remain unavailable; Kotlin/JUnit and APK assembly remain unverified.

## Decision

Stage21 adds repeatable native-boundary regression coverage without changing runtime behavior. The Android 0.4.0 release gates remain open. No merge, deployment, GitHub write, or server change was performed.

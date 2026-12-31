# AutoMindAI Android 0.4.0 — working integration

## Changes applied
- Set Android `versionCode` to `4`.
- Set Android `versionName` to `0.4.0`.
- Restored executable permission on the Gradle wrapper script in this working copy.

## Existing source included in the supplied archive
- Kotlin/Java Android application sources and unit tests.
- C++ JNI bridge and CMake configuration for llama.cpp.
- Runtime policy, model download and failover components.

## Verification
- Source ZIP integrity check passed before extraction.
- No Android build or unit-test run is claimed.
- The CMake configuration fetches llama.cpp from GitHub at configure time. A fully offline native build is therefore not established by this source archive.
- Faster-Whisper and Qwen3-TTS runtime integration have not been established by the supplied source tree.

## Preservation
- Original supplied ZIP remains unchanged.
- Existing source files are preserved except the Android version metadata above.

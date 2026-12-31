# AutoMindAI 0.4.0 — Stage 4 integration audit

## Changes in this stage
- Added `speech/Qwen3TtsPlayback.kt`, an Android playback adapter for audio returned by the existing authenticated Speech Gateway.
- Connected `MainActivity.speak()` to prefer remote Qwen3-TTS when a valid HTTPS Speech Gateway URL and bearer token are configured.
- Preserved Android `TextToSpeech` as the fallback when remote Qwen3-TTS is unavailable or returns an error.
- Reused the existing Speech Gateway URL/token settings; the token remains stored through Android Keystore.
- Added temporary generated-audio cache-file cleanup on completion, replacement, failure, and Activity teardown. This file is used only because Android MediaPlayer requires a file descriptor; microphone capture remains memory-only.
- Updated settings text to describe the shared Faster-Whisper/Qwen3-TTS gateway.

## Verification
- Speech Gateway tests: 6 passed.
- Memory Gateway tests: 5 passed.
- Total server tests: 11 passed.
- Python compileall: exit code 0.
- Android/Kotlin compilation: NOT RUN; Kotlin/Gradle/Android SDK toolchain is unavailable in this environment.
- Android device playback: NOT RUN.
- Live Qwen3-TTS inference: NOT VERIFIED; requires a deployed gateway with Qwen3-TTS weights and supported runtime.
- Full Android-to-server end-to-end: NOT VERIFIED.

## Known integration boundary
- Qwen3-TTS is now connected at the Android source level through `/v1/audio/speech`, but runtime success depends on the server's TTS engine being installed, configured, and healthy.
- Android system TTS remains available as fallback.
- No GitHub operations were performed.
- No skeleton, anatomy, or Skin Weights files were changed.

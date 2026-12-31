# Android phone readiness corrections — 2027-01-01

## Evidence from the supplied device screenshots

The APK launches and renders the local 2D photo. The user's supplied animated GIF is the app's selectable "3D GIF" presentation mode; it is not the UE5/MHR skeletal-mesh runtime. The chat request fails because the bundled Qwen3 GGUF file is absent, the configured OpenAI-compatible local server at `127.0.0.1:11434` is not running, and the cloud HTTPS URL/API key are empty. These conditions leave the chat client with no available inference backend; this is configuration/runtime readiness, not a network-wide Android crash.

The local SQLite knowledge store reports no notes. The remote semantic-memory endpoint/token are empty, so server-side PostgreSQL/Qdrant search is not configured. The screenshot shows no pending synchronization events or Gateway quarantines; this is not evidence that a remote sync session is active.

The federated network form has no configured WSS endpoints, remote device IDs, target device ID, or pairing token. Its device-ID inputs previously displayed a WSS URL placeholder and URI keyboard, which was misleading and has been corrected. No Gateway session can be established until valid server-issued connection details are supplied.

The speech Gateway URL/token are empty, so Faster-Whisper and Qwen3-TTS remote services are unavailable. Android SpeechRecognizer and Android TextToSpeech remain local fallback paths subject to microphone permission and installed voice availability.

## Root causes corrected in this change

1. A failed AI backend request, speech-recognition request, or TTS request previously called `publishAvatarState("error")`. That function changed the portrait's own activity to `error`, so a missing language model was incorrectly shown as a broken 2D avatar. Failures now preserve the portrait in `idle` and show a subsystem-specific status instead.
2. Android runtime policy treated an available graphics API as proof that a 3D avatar renderer existed. The Android UI now treats the bundled GIF as the user's 3D presentation mode and requires `AvatarPortraitView.hasThreeDimensionalGif` to be true, in addition to graphics support. The default profile is 2D if the GIF is not decoded. UE5/MHR skeletal runtime is still separate and is not packaged in this APK.
3. The model installer could finish and refresh its status while the live `EmbeddedLocalModelManager` still pointed at the previous GGUF until app restart. The verified model path is now switched from the background status refresh only after the pinned install marker and integrity check are accepted.
4. Device ID fields reused the URL hint and URI input type. Endpoint fields now have WSS hints/URI keyboards; Gateway and target device IDs have separate examples and plain-text keyboards.

## Validation

- Focused Android/avatar/network pytest suite on merged `main`: 68 passed, 20 subtests passed.
- Android Gradle unit tests on merged `main`: 165 passed, 0 skipped, 0 failures, 0 errors.
- Android Lint: completed without build-blocking errors; 94 findings remain (mostly existing SetTextI18n and GradleDependency warnings, plus resource/API warnings).
- Debug APK build: successful for `arm64-v8a` and `x86_64`.
- APK QA: passed; package `com.automindai`, version `0.4.0`, versionCode `4`, min SDK `26`, target SDK `36`; signature v2 verified.
- APK SHA-256: `a948c49707d0f47897ea253994ec716b07bafe1d9c64ebdd302186289a0b4858`.
- APK size: 12,904,246 bytes; debug signature verified with APK Signature Scheme v2.
- Main merge commit: `d79f24b`; the Android fix commit is `5eaca9c`.
- Artifact registry: `android-debug-apk-0.4.0-a948c49707d0f478-5b768d97`, publication `current`, validation `passed`.
- Server download copy: `/home/admin/AutoMindAI-0.4.0-phone-readiness-debug.apk`.

## Remaining external prerequisites / limits

- Install the bundled Qwen3 0.6B model on the phone or configure a reachable local/cloud model endpoint and valid credentials.
- Configure a trusted WSS Device Gateway endpoint, matching Gateway Device ID, target device ID and server-issued pairing token before federated modules can communicate.
- Configure Speech Gateway and Memory Gateway only when those services are deployed and credentials are available.
- Deploy the mobile avatar relay and its authenticated route before remote 3D presentation can connect.
- The bundled GIF is the supported 3D presentation mode in the Android UI. UE5.6/MHR skeletal rendering and a native packaged skeletal 3D runtime are not part of this APK. The production MHR asset gate remains closed.
- No ADB device was attached to the build host, so physical installation, microphone permission, visual rendering and on-device inference could not be verified in this run.

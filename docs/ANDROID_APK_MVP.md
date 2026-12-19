# AutoMindAI Android APK — MVP

## Current scope

The Android app is a mobile client for the existing AutoMindAI runtime, not a port of the C++ engine or Unreal Engine avatar. It currently provides:

- Native Android launcher activity, API 26 minimum.
- Editable secure WebSocket endpoint (wss://) saved in app-private preferences.
- JSON chat transport using OkHttp.
- Russian speech input through the Android speech-recognition service.
- Russian text-to-speech through Android TextToSpeech.
- Device hardware/runtime profile display is retained in the runtime package for diagnostics and will be brought into the main screen in a later increment.

## WebSocket message contract

Client sends one JSON object per message:

```json
{
  "type": "chat.message",
  "text": "user message",
  "conversation_id": "android"
}
```

The current client accepts a server response as JSON with the first non-empty field among text, content, or message. Plain text responses are also displayed. This is an initial transport contract; server-side adapter compatibility must be confirmed before production release.

## Security

- Only wss:// endpoints are accepted by the UI.
- Android cleartext traffic is disabled.
- No API key or cloud credential is stored in the APK.
- Credentials and pairing tokens must be added later through Android Keystore-backed enrollment, not hardcoded configuration.
- Speech recognition may be provided by the device's configured recognition service; it is not the Faster-Whisper local engine.

## Build

From this directory, with JDK 17, Gradle 9.9.4, Android SDK Platform 36 and Build Tools 36.0.0:

```bash
gradle :app:testDebugUnitTest
gradle :app:assembleDebug
gradle :app:connectedDebugAndroidTest
```

The debug artifact is generated at app/build/outputs/apk/debug/app-debug.apk.

## Release blockers

- The server-side WebSocket adapter and exact message schema need integration verification.
- No signed release APK is produced by this workflow; debug builds are CI artifacts only.
- CI runs Android UI smoke tests on an API 35 x86_64 cloud emulator (launcher screen, chat controls and rejection of non-TLS endpoints). This does not validate API 26, physical hardware, microphone capture, speech-service availability or audio quality.
- API-26 installation, reconnect/offline queue, permission behavior, pairing and real server integration remain release blockers until separately tested.
- The 3D avatar, Faster-Whisper, Qwen3-TTS, local Qwen inference and native C++ runtime are not yet embedded in the Android APK.

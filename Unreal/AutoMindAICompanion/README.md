# AutoMindAI Unreal Companion (UE 5.x)

Runtime plugin for an optional Unreal Engine companion process. The Qt desktop application remains the host and diagnostic control plane; Unreal is presentation-only.

## Install
1. Copy `AutoMindAICompanion` into `YourProject/Plugins/`.
2. Enable the plugin and the Unreal Engine `WebSockets` module.
3. Regenerate project files and build with the toolchain matching the installed UE 5.x release.
4. Start the Qt WebSocket server on IPv4 loopback. The host chooses the port and provides the per-launch token through its trusted process-launch channel.

## Multi-version Unreal Engine build

The plugin is no longer pinned to UE 5.6. Its supported engine family is **Unreal Engine 5.x**, covering UE 5.0 through UE 5.9, with UE 5.9.0 as the current latest released target (released 10 December 2026). The runtime compatibility API reports the exact engine version and compatibility band (5.0-5.3, 5.4-5.6, or 5.7-5.9). UE 5.10+, Engine 4.x, and a future UE major version remain gated pending a separate compatibility audit and validation.

On Windows, set `UE_ROOT` to the exact engine installation and run the generic build script:

```powershell
$env:UE_ROOT = "C:\\Program Files\\Epic Games\\UE_5.9" # change to an installed UE 5.0-5.9 root
.\\Build-UE.ps1
```

The script reads the installed engine version from `UnrealEditor.exe`, accepts UE 5.0-5.9 and rejects UE 5.10+ or unsupported major versions, and writes to a version-specific directory such as `BuildOutput/UE5.9-Win64`. It invokes that installation's own Unreal Automation Tool `BuildPlugin` and stores a matching versioned log. Existing package directories are not deleted automatically; choose a fresh `-PackageDirectory` for another build.

The legacy `Build-UE56.ps1` entry point remains available as a wrapper that explicitly requires UE 5.6. New builds should use `Build-UE.ps1`. The tracked sample project's default `EngineAssociation` is UE 5.9. The UE 5.6 validation workflow changes that field to 5.6 only inside its temporary CI checkout, preserving the legacy test without pinning the project to the older engine.

The version policy is recorded in [unreal-engine-compatibility.json](unreal-engine-compatibility.json). The policy defines the intended UE 5.x range; it does **not** claim that every minor release has already passed a native build. Each engine minor version must be built with its own installed toolchain before it can be marked verified. GitHub-hosted CI runs policy/contract tests only; it does not contain Unreal Engine.

For automated game/editor target validation, see [UE56_SELF_HOSTED_RUNNER_SETUP.md](UE56_SELF_HOSTED_RUNNER_SETUP.md) and [UE59_SELF_HOSTED_RUNNER_SETUP.md](UE59_SELF_HOSTED_RUNNER_SETUP.md). The repository has separate workflows for UE 5.6 and UE 5.9. Each requires a trusted self-hosted Windows runner with the exact engine installed; UE 5.9 remains pending until its native workflow passes. Do not treat the UE5.6 result as UE5.9 validation. GitHub-hosted runners do not include Unreal Engine; no native UE compile is claimed unless this workflow succeeds.

## Automatic launch from the Qt host
The GameInstance subsystem checks the inherited process environment during initialization. If `AUTOMINDAI_COMPANION_TOKEN` is present, it reads `AUTOMINDAI_COMPANION_HOST` and `AUTOMINDAI_COMPANION_PORT`, validates the host as loopback and starts the connection automatically. Missing token means offline/editor preview mode. The session ID is always adopted from the Qt host's `auth.accepted` response; the optional host-side session environment value is not trusted by Unreal.

A minimal C++ test project is provided in `Unreal/AutoMindAICompanionSample`. Copy this plugin into that project's `Plugins` folder before generating project files.

## Connection contract
Call `UGameInstanceSubsystem::StartCompanion(Token, "127.0.0.1", Port)` from trusted startup code. The client refuses non-loopback hosts.

The first WebSocket frame is the unversioned JSON object `{"type":"auth","token":"..."}`. The Qt host replies with `{"type":"auth.accepted","session_id":"..."}`. Unreal adopts the host-issued session ID; it does not generate a competing session. All later events use the v1 envelope containing `protocol`, `type`, `session_id`, `sequence` and `payload`.

After authentication Unreal sends `companion.ready` and a `companion.health` heartbeat every five seconds. Incoming messages are checked for protocol version, matching session, strictly increasing sequence and the 64 KiB size limit. `avatar.state` is broadcast through `OnAvatarState`.

If the socket closes or authentication does not complete within eight seconds, the client reconnects automatically with bounded exponential backoff (1, 2, 4, 8, 16, then 30 seconds). The per-launch token remains in memory only for the lifetime of the subsystem and is cleared by `StopCompanion` or host authentication rejection. Sequence counters are preserved when reconnecting to the same host session and reset only if the host issues a different session ID.

## Test avatar
Add `ACompanionTestAvatar` to a test level. It automatically subscribes to `OnAvatarState` on BeginPlay and removes the subscription on EndPlay. It reads the eight emotion channels from `payload.emotion` and changes its primitive head, eyes and mouth. No MetaHuman asset is required.

Example host event:
```json
{
  "protocol": 1,
  "type": "avatar.state",
  "session_id": "host-issued-session",
  "sequence": 12,
  "payload": {
    "emotion": {
      "joy": 0.8,
      "sadness": 0.0,
      "surprise": 0.1,
      "empathy": 0.5,
      "interest": 0.7,
      "fatigue": 0.0,
      "motivation": 0.6,
      "curiosity": 0.9
    }
  }
}
```

## Facial morph mapping
`UEmotionAvatarComponent` accepts all eight semantic emotion channels and maps the channels with direct facial expressions to the generated assistant GLB morph targets, including `mouthSmileLeft/Right`, `mouthFrownLeft/Right`, `jawOpen`, `browInnerUpLeft/Right`, `browDownLeft/Right` and `mouthPucker`. Fatigue remains an emotional/behavioral signal and is intentionally not mapped to `eyeBlinkLeft/Right`; a persistent fatigue-to-blink mapping would leave the eyes partly closed. Eye closure is owned by the dedicated eye-gaze/blink controller. For the full Unreal companion path, prefer `UFaceCurveDriverComponent`, which consumes emotion, gaze and speech-viseme events. Use only one component to write a given face mesh's curves or morph targets. The CI-generated `avatar_morph_manifest.json` is the source of truth for mesh and target names. Confirm that the selected Unreal SkeletalMesh contains these targets before use.

## Security and limitations
- The Qt host binds to loopback; the Unreal client accepts only `127.0.0.1`.
- Use a fresh cryptographically random token per launch; never hard-code or log it.
- The Qt host owns the session ID and authoritative avatar state.
- The companion has no ECU, shell, arbitrary file, or diagnostic-command interface.
- Unreal compilation and in-editor runtime tests require an installed matching UE 5.0-5.9 environment; GitHub-hosted CI does not validate native Unreal compilation.
- UE automation tests and the exact MetaHuman Control Rig adapter remain future work.

## MHR expression transport

After the existing authenticated v1 WebSocket handshake, the host may send an `avatar.mhr.expression` envelope. Its `payload.coefficients` field must be an array of exactly 72 numeric values. The client validates the normal v1 protocol version, session ID, monotonic sequence and 64 KiB message bound before broadcasting the frame. The runtime component rejects malformed arrays and non-finite values, clamps finite coefficients to [0,1], and forwards the frame to the selected existing face output component.

To release the MHR layer, send `avatar.mhr.expression.cleared` with an empty payload. The component unsubscribes during EndPlay. Example payload shape (the outer protocol/session/sequence fields are still required): `{"type":"avatar.mhr.expression","payload":{"coefficients":[/* 72 numeric values */]}}`.

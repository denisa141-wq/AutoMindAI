# AutoMindAI Unreal Companion (UE 5.6+)

Runtime plugin for an optional Unreal Engine companion process. The Qt desktop application remains the host and diagnostic control plane; Unreal is presentation-only.

## Install
1. Copy `AutoMindAICompanion` into `YourProject/Plugins/`.
2. Enable the plugin and the Unreal Engine `WebSockets` module.
3. Regenerate project files and build with the same UE 5.6+ toolchain.
4. Start the Qt WebSocket server on IPv4 loopback. The host chooses the port and provides the per-launch token through its trusted process-launch channel.

## Connection contract
Call `UGameInstanceSubsystem::StartCompanion(Token, "127.0.0.1", Port)` from trusted startup code. The client refuses non-loopback hosts.

The first WebSocket frame is the unversioned JSON object `{"type":"auth","token":"..."}`. The Qt host replies with `{"type":"auth.accepted","session_id":"..."}`. Unreal adopts the host-issued session ID; it does not generate a competing session. All later events use the v1 envelope containing `protocol`, `type`, `session_id`, `sequence` and `payload`.

After authentication Unreal sends `companion.ready` and a `companion.health` heartbeat every five seconds. Incoming messages are checked for protocol version, matching session, strictly increasing sequence and the 64 KiB size limit. `avatar.state` is broadcast through `OnAvatarState`.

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

## MetaHuman facial mapping
`UEmotionAvatarComponent` exposes eight semantic channels and a configurable semantic-to-morph map. The defaults are illustrative ARKit-style morph names, not a universal MetaHuman rig contract. Verify the selected face mesh morph targets or map the semantic channels to the project's actual MetaHuman Control Rig curves.

## Security and limitations
- The Qt host binds to loopback; the Unreal client accepts only `127.0.0.1`.
- Use a fresh cryptographically random token per launch; never hard-code or log it.
- The Qt host owns the session ID and authoritative avatar state.
- The companion has no ECU, shell, arbitrary file, or diagnostic-command interface.
- Reconnect/backoff, UE automation tests and the exact MetaHuman Control Rig adapter remain future work.
- Unreal Engine compilation and in-editor runtime tests require an installed UE 5.6+ environment; GitHub Qt CI does not validate Unreal compilation.

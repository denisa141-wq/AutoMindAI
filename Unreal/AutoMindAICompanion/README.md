# AutoMindAI Unreal Companion (UE 5.6+)

Runtime plugin skeleton for a separate Unreal process. Qt remains the host and WebSocket server; Unreal is presentation-only.

## Install
1. Copy `AutoMindAICompanion` into `YourProject/Plugins/`.
2. Enable the plugin and the WebSockets engine module.
3. Regenerate project files and build with the same UE 5.6+ toolchain.
4. Start the Qt WebSocket server on `127.0.0.1:8765` (port is configurable by the caller).

## Connection contract
Call `UGameInstanceSubsystem::StartCompanion(Token, "127.0.0.1", Port)` from trusted startup code. The client refuses non-loopback hosts and sends `companion.auth` only after connection. Qt must answer with `companion.authenticated`; only then Unreal sends `companion.ready` and starts a 5-second `companion.health` heartbeat. Auth failure closes the connection.

Incoming `avatar.state` messages are broadcast through `OnAvatarState`. Bind the event to the avatar actor and call `UEmotionAvatarComponent::ApplyEmotionJson`.

Example state:
```json
{"type":"avatar.state","emotions":{"joy":0.8,"sadness":0.0,"surprise":0.1,"empathy":0.5,"interest":0.7,"fatigue":0.0,"motivation":0.6,"curiosity":0.9}}
```

## MetaHuman facial mapping
The component exposes eight semantic channels and a configurable semantic-to-morph map. The defaults are illustrative ARKit-style morph names, not a universal MetaHuman rig contract. Verify the actual face mesh morph targets or map the semantic channels to the project's MetaHuman Control Rig curves. MetaHuman rigs differ by asset/version.

## Test avatar
The plugin deliberately does not require MetaHuman. Create a basic UE Character/Actor with a skeletal mesh (or any placeholder mesh), add `UEmotionAvatarComponent`, and bind the incoming state event. This validates transport, auth, JSON parsing and emotion values before licensed MetaHuman assets are added.

## Security / limitations
- Bind only to IPv4 loopback; do not expose this port on LAN.
- Use a fresh random token per launch; never hard-code or log it.
- This initial scaffold does not implement TLS (loopback only), reconnect backoff, protocol sequence/replay checks, message-size caps, or a full MetaHuman Control Rig adapter. Add these before production.
- A Qt server implementation must use the exact message names above. Adjust the acknowledgement event if the existing Qt protocol uses a different name.
- Build/runtime tests require an installed Unreal Engine 5.6+ environment; they cannot be claimed from source creation alone.

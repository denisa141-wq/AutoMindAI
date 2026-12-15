# AutoMindAI Companion Sample (UE 5.6)

Minimal C++ project for validating the Unreal Companion plugin and its Qt WebSocket link. It spawns a primitive test avatar, floor and camera at runtime; no MetaHuman or external mesh is required.

## Setup

1. Install Unreal Engine 5.6 or newer with the C++ toolchain.
2. Copy the complete `Unreal/AutoMindAICompanion` plugin folder from this repository into `Unreal/AutoMindAICompanionSample/Plugins/AutoMindAICompanion`.
3. Right-click `AutoMindAICompanionSample.uproject` and generate IDE project files.
4. Build target `AutoMindAICompanionSampleEditor` in Development Editor configuration.
5. Open the project and press Play. Without the Qt launcher it runs in offline preview mode.
6. When launched by the Qt host, the GameInstance subsystem reads `AUTOMINDAI_COMPANION_HOST`, `AUTOMINDAI_COMPANION_PORT` and `AUTOMINDAI_COMPANION_TOKEN` from its inherited process environment and connects automatically. The token is never placed in the project file or command line.

The host must supply a fresh random token and bind its WebSocket server to IPv4 loopback. The companion rejects non-loopback hosts.

## Validation boundary

Qt protocol and GLB generation are covered by GitHub Actions. Unreal compilation and in-editor Play validation require a machine with Unreal Engine 5.6+ installed; they are not claimed as passed by repository CI.

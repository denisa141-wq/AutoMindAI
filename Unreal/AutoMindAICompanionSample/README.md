# AutoMindAI Companion Sample (UE 5.9 baseline; plugin compatibility: UE 5.0-5.9)

Minimal C++ project for validating the Unreal Companion plugin and its Qt WebSocket link. It spawns a primitive test avatar, floor and camera at runtime; no MetaHuman or external mesh is required.

## Setup

1. Install Unreal Engine 5.9 with the C++ toolchain for the checked-in sample baseline. To validate UE 5.6, use a disposable project copy with EngineAssociation set to 5.6 and run the native Editor build there.
2. Copy the complete `Unreal/AutoMindAICompanion` plugin folder from this repository into `Unreal/AutoMindAICompanionSample/Plugins/AutoMindAICompanion`.
3. Right-click `AutoMindAICompanionSample.uproject` and generate IDE project files.
4. Build target `AutoMindAICompanionSampleEditor` in Development Editor configuration.
5. Open the project and press Play. Without the Qt launcher it runs in offline preview mode.
6. When launched by the Qt host, the GameInstance subsystem reads `AUTOMINDAI_COMPANION_HOST`, `AUTOMINDAI_COMPANION_PORT` and `AUTOMINDAI_COMPANION_TOKEN` from its inherited process environment and connects automatically. The token is never placed in the project file or command line.

The host must supply a fresh random token and bind its WebSocket server to IPv4 loopback. The companion rejects non-loopback hosts.

## Validation boundary

Qt protocol and GLB generation are covered by GitHub Actions. Native Unreal Editor/runtime execution is not a required project gate and is not included in CI acceptance.

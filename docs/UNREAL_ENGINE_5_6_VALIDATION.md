# Unreal Engine 5.6 native validation

This validation is separate from the Qt/GLB GitHub-hosted CI. It compiles the actual Unreal plugin and sample project using a locally installed, licensed Unreal Engine 5.6 toolchain.

## Required runner

Use a dedicated Windows 10/11 x64 machine or isolated VM with:

- Unreal Engine **5.6.x** installed from an authorized Epic Games installation.
- Visual Studio 2022 with the C++ desktop workload and the Windows 10/11 SDK required by that UE installation.
- Git and a GitHub Actions self-hosted runner registered to this repository.
- At least 100 GB of free disk space recommended for the engine, intermediate files and build cache.
- A machine-level environment variable `UE_ROOT` pointing to the engine root, for example `C:\Program Files\Epic Games\UE_5.6`.

Register the runner with these exact labels:

- `self-hosted`
- `Windows`
- `UE5.6`

The workflow intentionally runs only on pushes to the dedicated validation branch or by manual dispatch. Do not attach this runner to untrusted repositories or execute unreviewed pull-request code on it. A self-hosted runner has access to the machine account and installed engine.

## What the workflow checks

Workflow: `.github/workflows/ue56-native-validation.yml`

1. Checks `UE_ROOT`, UnrealBuildTool, UnrealEditor and the sample project's UE 5.6 association.
2. Parses the plugin descriptor and checks that the runtime module is declared.
3. Copies the plugin into the isolated sample project's `Plugins` folder.
4. Builds `AutoMindAICompanionSample` for Win64 Development.
5. Builds `AutoMindAICompanionSampleEditor` for Win64 Development, exercising UnrealHeaderTool and editor-target module integration.
6. Uploads both build logs even when a build fails.

A green result means the plugin and sample project compile against the installed UE 5.6 toolchain. It does not by itself prove the live WebSocket connection, avatar animation quality, or MetaHuman curve compatibility.

## Run it

1. Install and register the Windows runner with the labels above.
2. Set machine-level `UE_ROOT`, then restart the GitHub Actions runner service so it inherits the variable.
3. Push the `ci/ue56-native-validation` branch. The workflow is configured to run automatically for changes under `Unreal/` and for its own workflow file.
4. Open Actions → **AutoMindAI Unreal Engine 5.6 native validation**.
5. Inspect both game and editor build results. If a job fails, download `ue56-native-build-logs` and use the first compiler/UHT error as the root cause.

If the runner is offline or does not have the `UE5.6` label, the job remains queued; this is not a successful test.

## Runtime verification after compilation

The compile workflow is a prerequisite. End-to-end verification still needs the Qt host and UE sample to run on the same Windows machine:

- Start the Qt host on IPv4 loopback and provide a fresh per-launch token to the UE process through the trusted launcher.
- Confirm the auth exchange, `companion.ready`, and recurring `companion.health` messages.
- Send all eight emotion channels and verify the test avatar reacts.
- Stop/restart the host and verify reconnect backoff, re-authentication and sequence/session handling.
- Confirm a rejected token stops reconnecting and that the token is not written to logs.
- Record logs and a screen capture as CI artifacts or a manual test report.

Do not report runtime validation as complete based only on a successful compile.

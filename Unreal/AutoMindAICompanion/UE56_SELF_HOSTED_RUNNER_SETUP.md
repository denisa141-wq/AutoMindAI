# Unreal Engine 5.6 self-hosted runner setup

This runner is required by `.github/workflows/ue56-native-validation.yml`. It compiles the sample game and editor targets against the locally installed Unreal Engine 5.6 toolchain.

## Security first

This repository is public. A self-hosted runner is a machine on your network. **Do not trigger this workflow from `pull_request` events.** Fork pull requests can modify workflow files, so a job-level condition inside a pull-request workflow is not a sufficient security boundary: the proposed workflow itself may remove that condition.

The UE 5.6 workflow therefore accepts only:
- pushes to the dedicated trusted branch `ci/ue56-native-validation`;
- manual `workflow_dispatch` runs initiated by an authorized repository user.

Keep write access to the repository and the dedicated validation branch restricted to trusted maintainers. Protect `main` and `ci/ue56-native-validation` with repository rulesets/branch protection, require review for workflow changes under `.github/workflows/**`, and do not allow untrusted users to push to the validation branch. Manual dispatch requires repository write access. Review workflow changes before merging them into the default branch.

Prefer a dedicated Windows machine or disposable VM, not a workstation containing personal files, saved browser sessions, SSH keys, signing keys, or production credentials. Run the runner under a dedicated least-privilege Windows account.

Do not publish or paste the runner registration token into issues, pull requests, chat, source files, or logs. It is short-lived and must be obtained directly from the repository's GitHub Actions runner settings when configuring the machine.

## Machine prerequisites

- Windows 10/11 x64.
- Unreal Engine 5.6 installed locally, with the Win64 toolchain required by the engine.
- Visual Studio 2022 with the C++ desktop workload and Windows SDK components required by the installed UE 5.6 release.
- Git for Windows.
- Sufficient free disk space for the engine, sample project, intermediate files, and build cache.
- A dedicated Windows account for the runner is recommended.

## Configure the engine path

Open PowerShell as the Windows account that will run the agent. Set `UE_ROOT` to the actual Unreal Engine 5.6 installation directory. Example only:

```powershell
$ueRoot = "C:\Program Files\Epic Games\UE_5.6"
if (-not (Test-Path (Join-Path $ueRoot "Engine\Build\BatchFiles\Build.bat"))) {
    throw "UE 5.6 Build.bat was not found. Correct UE_ROOT before continuing."
}
[Environment]::SetEnvironmentVariable("UE_ROOT", $ueRoot, "User")
$env:UE_ROOT = $ueRoot
```

The workflow checks both `Build.bat` and `UnrealEditor.exe`, and verifies that the sample project's `EngineAssociation` is `5.6`.

## Register the GitHub Actions runner

1. Open the repository on GitHub.
2. Go to **Settings → Actions → Runners → New self-hosted runner**.
3. Select **Windows** and **x64**.
4. Follow GitHub's displayed download and configuration commands on the dedicated machine. Use the registration token only in that local terminal.
5. During configuration, add all three labels: `self-hosted`, `Windows`, and `UE5.6`. Keep the default labels as well.
6. Start the runner interactively for the first validation. Install it as a Windows service only after the interactive test succeeds and only if the machine is dedicated to CI.

Do not commit the downloaded runner package or its `.credentials` files to this repository.

## Run and verify

- In GitHub, open **Actions → AutoMindAI Unreal Engine 5.6 native validation**.
- Run the workflow manually with **Run workflow** from an authorized account, or push a change under `Unreal/**` to `ci/ue56-native-validation`.
- Confirm that the runner is shown as **Idle** before dispatch.
- The job must complete both `AutoMindAICompanionSample Win64 Development` and `AutoMindAICompanionSampleEditor Win64 Development` builds.
- Inspect the uploaded `ue56-native-build-logs` artifact if a build fails.

A successful native compile validates C++/UHT/editor integration. It does **not** prove live MetaHuman facial animation, curve-name compatibility, Russian phoneme quality, or audio/viseme timing in a running scene. Those require a licensed MetaHuman asset, the project's Face Animation Blueprint wiring, and a Russian audio test fixture.

## Troubleshooting

- **Job remains queued:** verify the runner is online and has the exact `UE5.6` label.
- **UE_ROOT is missing:** set the user environment variable, then restart the runner process/service.
- **Build.bat or UnrealEditor.exe missing:** correct `UE_ROOT` to the engine installation root.
- **Toolchain errors:** install the C++ and Windows SDK components required by that exact UE 5.6 installation.
- **Out of disk space:** clean only generated build/cache directories after stopping the runner; never delete the engine or source workspace while a job is active.

# Unreal Engine 5.6 self-hosted runner setup

This runner is required by `.github/workflows/ue56-native-validation.yml`. It compiles the sample game and editor targets against the locally installed Unreal Engine 5.6 toolchain, then imports the official Meta MHR FBX set into a temporary sample-project content folder for native UE validation.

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
- At least 100 GB of free disk space recommended for the engine, sample project, downloaded MHR FBX archive, imported assets, intermediate files and build cache.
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

The tracked sample project defaults to the current UE 5.9 target. The UE 5.6 validation workflow changes `EngineAssociation` to `5.6` only in its disposable checkout before building; it does not modify the committed project file. The workflow then checks `Build.bat`, `UnrealEditor.exe` and `UnrealEditor-Cmd.exe` against the installed UE 5.6 toolchain.

## Register the GitHub Actions runner

1. Open the repository on GitHub.
2. Go to **Settings → Actions → Runners → New self-hosted runner**.
3. Select **Windows** and **x64**.
4. Follow GitHub's displayed download and configuration commands on the dedicated machine. Use the registration token only in that local terminal.
5. During configuration, add all three labels: `self-hosted`, `Windows`, and `UE5.6`. Keep the default labels as well.
6. Start the runner interactively for the first validation. Install it as a Windows service only after the interactive test succeeds and only if the machine is dedicated to CI.

Do not commit the downloaded runner package or its `.credentials` files to this repository.

## What the UE 5.6 workflow validates

1. Builds `AutoMindAICompanionSample` for Win64 Development.
2. Builds `AutoMindAICompanionSampleEditor` for Win64 Development.
3. Downloads official Meta MHR v1.0.1 `assets.zip` from the upstream release and verifies all seven FBX files against `MHR_FBX_SHA256_MANIFEST.json`.
4. Runs `tools/import_mhr_lods_into_unreal.py` in `UnrealEditor-Cmd.exe` using the project's enabled Python Editor Script and Editor Scripting Utilities plugins.
5. Requires one MHR SkeletalMesh with 126 canonical bones, seven LODs, non-zero vertices in every LOD and 117 morph targets.
6. Packages the AutoMindAI Companion plugin for Win64.

The importer does not transfer legacy skin weights, rename bones, rebuild the hierarchy or modify the source FBX files. It writes `ue56_mhr_import_report.json` only after the import and automated checks pass.

## Run and verify

- In GitHub, open **Actions → AutoMindAI Unreal Engine 5.6 native validation**.
- Run the workflow manually with **Run workflow** from an authorized account, or push a change under the listed validation paths to `ci/ue56-native-validation`.
- Confirm that the runner is shown as **Idle** before dispatch.
- Confirm all build steps and the native MHR import step complete successfully.
- Download `ue56-native-build-and-mhr-import-report` and inspect the report and Unreal logs.

A successful commandlet import verifies asset creation and structural import gates. It does **not** by itself prove visual deformation quality, Physics Asset correctness, IK behavior, animation retargeting, MetaHuman RigLogic or facial animation quality. Those require a visual Editor review and recorded deformation tests.

## Troubleshooting

- **Job remains queued:** verify the runner is online and has the exact `UE5.6` label.
- **UE_ROOT is missing:** set the user environment variable, then restart the runner process/service.
- **Build.bat, UnrealEditor.exe or UnrealEditor-Cmd.exe missing:** correct `UE_ROOT` to the engine installation root.
- **Python commandlet unavailable:** confirm `PythonScriptPlugin` and `EditorScriptingUtilities` are enabled in the sample `.uproject`.
- **MHR download/hash fails:** do not bypass the SHA-256 check; verify upstream release availability and the committed manifest.
- **Import reports an existing destination mismatch:** inspect the sample project's generated MHR asset and remove/rename only that disposable sample asset after review. Do not overwrite any production avatar asset.
- **Out of disk space:** clean only generated build/cache directories after stopping the runner; never delete the engine or source workspace while a job is active.

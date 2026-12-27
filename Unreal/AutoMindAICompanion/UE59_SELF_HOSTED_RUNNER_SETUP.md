# Unreal Engine 5.9 native runner setup

This runner is required by `.github/workflows/ue59-native-validation.yml`. It compiles the AutoMindAI Companion sample against an installed Unreal Engine 5.9 toolchain and imports the official Meta MHR FBX set to validate the 126-bone rig, seven LODs and 117 morph targets.

## Security

The repository is public. Do not run pull-request code on this self-hosted runner. The workflow accepts only manual dispatch by an authorized repository user or pushes to the trusted branch `ci/ue59-native-validation`.

Use a dedicated Windows VM or machine, a least-privilege runner account, and no personal browser sessions, SSH keys, signing keys or production credentials. Restrict write access to the validation branch and review all workflow changes. Never publish runner registration tokens.

## Prerequisites

- Windows 10/11 x64.
- Unreal Engine 5.9 installed through an authorized Epic distribution channel.
- Visual Studio 2022 with the C++ desktop workload and Windows SDK required by the installed UE 5.9 release.
- Git for Windows and sufficient free disk space for the engine and sample build.
- A dedicated GitHub Actions self-hosted runner.

Set the user environment variable `UE_ROOT` to the actual UE 5.9 installation directory. The workflow checks for `Build.bat`, `UnrealEditor.exe` and `UnrealEditor-Cmd.exe`, and verifies the engine reports version 5.9.

Register the runner in **Repository Settings → Actions → Runners → New self-hosted runner**, select Windows x64, and add the labels `self-hosted`, `Windows` and `UE5.9`. Keep the runner offline until the engine and toolchain are ready.

## Validation performed

1. Builds the sample game and editor targets for Win64 Development.
2. Downloads official Meta MHR v1.0.1 assets and checks all seven FBX SHA-256 values.
3. Imports the LOD set into a temporary sample project.
4. Requires 126 canonical bones, seven LODs and 117 morph targets.
5. Packages AutoMindAI Companion for UE 5.9.

The workflow explicitly sets the sample project's EngineAssociation to 5.9 in its temporary checkout. The checked-in sample project also uses 5.9 as its baseline; this runner does not validate UE 5.6. The importer does not transfer legacy skin weights, rename bones, rebuild the hierarchy or modify source FBX assets.

A green job is required before marking UE 5.9 native compatibility as verified. It does not replace visual deformation, retargeting, MetaHuman RigLogic or facial animation review.

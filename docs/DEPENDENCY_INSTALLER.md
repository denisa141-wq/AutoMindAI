# AutoMindAI Dependency Installer

Status: implementation contract; platform installers are not yet production-enabled.

## Goals

The installer resolves and configures only dependencies required by the selected AutoMindAI feature profile. It must choose the newest stable release that is compatible with the AutoMindAI version, operating system, CPU architecture, runtime ABI, and detected hardware. A release being newer does not make it compatible.

The catalog in `assets/dependency_catalog.v1.json` is the source of package identities, official source locations, platform coverage, and security defaults. Qwen3-TTS is represented as the `qwen-tts` PyPI runtime package plus a separately pinned `Qwen/Qwen3-TTS-12Hz-1.7B-CustomVoice` model artifact; package installation and multi-gigabyte model download are separate user-selectable operations. Runtime version resolution must produce a lock record containing the exact version, artifact URL, SHA-256 digest, source host, detected platform, compatibility decision, and installation timestamp. Never install from an unlisted host.

## Required pipeline

1. Detect OS, OS version, architecture, CPU, RAM, GPU/VRAM, available disk, power and thermal state. Unknown telemetry stays unknown.
2. Resolve a compatible stable release from the package's official metadata. Reject prereleases unless a separately approved development profile requests them.
3. Download to a staging directory over HTTPS. Enforce host allowlists, size limits, redirect policy and timeouts.
4. Verify SHA-256 against trusted release metadata. Verify platform signatures where the publisher provides them. A missing required digest or invalid signature is a hard failure.
5. Inspect archive paths before extraction; reject traversal, links escaping the staging root, unexpected executables and oversized expansion.
6. Install into an AutoMindAI-managed location where platform rules permit. Use OS package managers only through explicit adapters and package IDs; never execute arbitrary catalog-provided shell commands.
7. Apply a generated, reversible AutoMindAI configuration. Do not silently rewrite global user configuration.
8. Run package-specific health checks and record the result. Mark a component ready only after the health check succeeds.
9. On failure, roll back files and configuration changed by this transaction. Never delete user data or downgrade an existing component automatically.

## Platform rules

- Windows: prefer signed upstream installers or vetted package-manager IDs. Verify Authenticode when available. Do not install advertising bundles, desktop shortcuts, browser add-ons or startup entries.
- Linux: use the detected distribution's supported package manager and configured official repositories. Do not mix repositories from unrelated distributions.
- macOS: verify Developer ID/notarization when applicable and respect Apple platform restrictions. Do not bypass Gatekeeper.
- Android: package native dependencies in the APK/AAB or use app-private data. Do not install external desktop runtimes or request package-install privileges for dependencies.
- iOS/iPadOS: dependencies must be linked or embedded within platform rules. No downloaded executable code or external runtime installation.

## Hardware-aware configuration

Use the existing `HardwareSnapshot` and runtime profile policy as inputs. Backend selection must be confirmed by adapter initialization and self-test; a display GPU is not proof of AI compute. Select CPU/GPU execution providers and model quantization only after checking available memory and compatibility. Heavy downloads and indexing are deferred while the user is active or the device is resource-constrained.

PostgreSQL and Qdrant are optional services. Prefer app-managed isolated instances where licensing and platform support permit; otherwise explain the user-managed setup. Do not enable service autostart by default.

## User-visible defaults

- No desktop shortcuts for AutoMindAI or its dependencies by default.
- No third-party startup entries.
- No bundled adware or unrelated applications.
- No silent elevation, driver installation, BIOS changes, overclocking or power-plan changes.
- Optional large models are not downloaded without an explicit feature/profile choice.
- Provide check, repair, update and rollback operations with an auditable log.

## Current implementation boundary

The implementation now includes a PyPI JSON resolver for Faster-Whisper and Qwen3-TTS, plus a GitHub Releases resolver for ONNX Runtime and Qdrant. It selects the newest stable, non-yanked wheel compatible with the active Python/OS/CPU tags, rejects source distributions, validates Python requirements, HTTPS redirects, allowlisted artifact hosts and SHA-256 metadata, and only emits a proposed artifact record; it never installs or executes the wheel. The implementation also includes the catalog contract, its static validator, and a C++ hardware-aware install-decision policy. The policy rejects unverified artifacts, incompatible platforms/architectures, unknown or insufficient resources, prereleases and unsafe downgrades. It does not yet download, execute, install, update or remove packages. The GitHub Releases resolver accepts only the configured owner/repository, stable published releases, exactly one catalog-regex-matched asset for the requested platform/architecture, HTTPS allowlisted download hosts, bounded asset size, and a valid SHA-256 digest returned by GitHub. Missing or ambiguous digests/assets fail closed. A separate downloader now streams artifacts into a private staging directory, enforces redirect and byte limits, checks Content-Length and release size, hashes while writing, fsyncs, and atomically publishes only after the trusted SHA-256 matches. It never extracts, executes, or installs content. Archive extraction now supports ZIP and TAR/TAR.GZ in an isolated temporary directory with atomic publication, per-file and total expansion limits, compression-ratio limits, duplicate/case-collision rejection, Windows path-name rejection, and fail-closed rejection of symlinks, hardlinks, and special files. It is covered by CI but is not yet wired into the installer transaction. A detached Ed25519 verifier now validates canonical artifact identity manifests against an explicitly supplied pinned keyring; unknown keys, missing trust roots, malformed signatures, and tampered metadata fail closed. No publisher public keys are configured in the catalog yet, so this verifier is a security primitive rather than proof that any current dependency publisher signature has been verified. A unified artifact-preparation gate now verifies the pinned Ed25519 manifest signature, then checks the downloaded file's exact signed size and SHA-256, and only then invokes safe extraction. Unknown or absent publisher keys fail closed; this gate does not enable installation until trusted publisher keys are provisioned. Package-manager adapters, installer-transaction integration, filesystem rollback, hardware tuning, and GUI/CLI integration remain subsequent milestones. No archive contents are executed. Unreal Engine 5.6 is not silently installed; its license, launcher and content requirements need a separate guided prerequisite flow.


### Verified-stream extraction

The artifact preparation gate opens the downloaded artifact once with no-follow semantics where supported, validates the opened file identity and signed size, hashes that descriptor, rewinds it, and passes the same open stream to the ZIP/TAR extractor. It does not reopen the artifact by path after verification. A regression test replaces the path between verification and extraction and asserts that only the originally verified bytes are extracted.

## C++ transaction orchestration boundary

The C++ core includes an `InstallExecutor` that enforces the ordered resolve, download, verify, stage, install, health-check, and explicit commit sequence. Every step, including commit and rollback, is a required callback. The commit callback must finalize publication atomically and, if it returns false or throws, leave the rollback snapshot intact. Only after that callback succeeds does the transaction enter `Committed`. Any failed or throwing operation invokes rollback exactly once. The transaction reaches `RolledBack` only when the rollback callback reports successful restoration; otherwise it remains `Failed` and the executor returns `RollbackFailed`.

This executor is orchestration, not a production platform installer. The callbacks are not yet bound to the Python Ed25519/verified-stream extraction pipeline or to concrete OS-specific file publication and snapshot restoration. Until those adapters exist and are integration-tested, dependency installation must remain disabled. The rollback callback contract requires the platform adapter to clean transaction-owned temporary data and restore any previous installation without deleting user data.

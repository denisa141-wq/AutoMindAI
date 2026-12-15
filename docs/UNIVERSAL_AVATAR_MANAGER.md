# Universal Avatar Manager (UAM)

Status: architecture contract / implementation plan. This document does not claim that runtime import, retargeting, or lip-sync is already implemented.

## Goal
Allow the user to select any supported and validated avatar without coupling the character to AutoMindAI's intelligence, memory, voice, or emotion state. The avatar is a presentation endpoint. The conversation engine and persistent profile remain independent of the selected mesh.

## Supported asset strategy
Unreal Engine does not natively guarantee that arbitrary FBX/GLB files can be imported at runtime. Use two explicit paths:
1. Installed avatar: import FBX/GLB in the Unreal Editor using the matching importer/plugin, validate it, create a UAvatarProfile data asset, and package the resulting Skeletal Mesh, Anim Blueprint, materials, and textures. Runtime selection loads only packaged/approved assets.
2. User-supplied avatar: copy the source file into a quarantine/import workspace, validate format, size, skeleton, materials, morph targets and licensing metadata, then run an editor-side or external conversion pipeline. Do not execute scripts or shaders embedded in an asset. Do not advertise arbitrary runtime import until a separately tested importer exists.
Initial target formats: FBX and glTF 2.0/GLB through editor-side import. Runtime selection uses Unreal assets, not raw source files.

## Architecture boundaries
- UAvatarProfile (UPrimaryDataAsset): stable ID, display name, asset references, skeleton family, semantic face-control map, viseme map, eye-control map, capability flags, source/license metadata and validation report.
- UAvatarManagerSubsystem (UGameInstanceSubsystem): enumerate profiles, select profile, asynchronously load approved assets, activate/deactivate presentation actor, preserve selection, and broadcast state changes.
- UAvatarCompatibilityValidator: validate required components and capability claims before activation. Missing optional capabilities degrade gracefully; invalid skeleton/mesh references reject activation.
- UAvatarRetargetingAdapter: use IK Rig/IK Retargeter assets per supported skeleton family. Never assume one animation skeleton fits every character.
- UAvatarFaceAdapter: map semantic controls (blink_left, blink_right, jaw_open, smile, brow_inner_up, etc.) to each avatar's morph targets or animation curves.
- UAvatarSpeechAdapter: convert audio/phoneme/viseme events into semantic mouth controls. Audio amplitude is only a fallback, not accurate phoneme lip-sync.
- UAvatarGazeAdapter: drive eye aim and blink controls where the rig supports them.
- UAvatarEmotionAdapter: map the existing eight AutoMindAI emotion channels to face/body controls. Emotion values remain owned by the host; the avatar adapter only renders them.

## Independence contract
The selected avatar ID may be stored in presentation settings. It must not be stored as part of conversational memory or used as a key for memory, personality, voice identity, diagnostics, or vehicle data. Replacing an avatar must not reset or migrate those systems.

## Capability levels
| Level | Requirements | Expected behavior |
|---|---|---|
| A - Preview | valid mesh/materials | render and rotate; no animation guarantee |
| B - Body | compatible skeleton + retarget profile | idle, gestures, head/body pose |
| C - Face | face rig + semantic curve/morph map | blink, gaze, emotion expressions |
| D - Speech | jaw + viseme map and timed speech events | phoneme/viseme lip-sync |
| E - Full | B+C+D plus validated hair/cloth secondary motion | complete presentation |
Do not silently label an avatar as fully compatible when it only meets Preview level.

## Selection lifecycle
1. Read profile and validation report.
2. Check asset references and required capability level.
3. Load required assets asynchronously.
4. Spawn a staging actor off-screen.
5. Verify skeletal mesh, animation instance, face component and adapters.
6. Apply current emotion/gaze/speech state to staging actor.
7. Swap active actor only after successful validation.
8. Persist selected profile ID atomically.
9. Release previous actor/assets when no longer referenced.
10. On failure, keep the previous avatar active and report a user-readable reason.

## Security and reliability
- Accept only supported extensions and bounded file sizes.
- Import into a quarantine directory; never execute asset-provided scripts.
- Treat textures/materials as untrusted input and use safe import settings.
- Record source hash, importer version, engine version, license/source and validation report.
- Do not overwrite the currently active avatar during import.
- Keep a last-known-good profile and atomic settings backup.
- Never download/import assets from arbitrary URLs without explicit user action.
- Do not redistribute MetaHuman or marketplace assets unless their licenses permit it.

## Initial implementation sequence
1. Add profile schema and capability enums.
2. Add profile registry/subsystem for packaged Unreal assets.
3. Add compatibility validation and a test avatar profile.
4. Add selection UI and persistent profile ID.
5. Connect existing eight-channel emotion driver through semantic mappings.
6. Add skeleton-family retarget assets and validate idle/gesture playback.
7. Add viseme event bridge and speech curve mapping.
8. Add editor-side import/validation tooling for FBX and GLB.
9. Add end-to-end Windows build, asset validation, selection rollback and regression tests.

## Acceptance criteria
- Selecting a packaged test avatar changes only the presentation actor.
- Conversation, memory, voice configuration and emotion source remain unchanged.
- Failed selection leaves the previous avatar active.
- Unsupported or malformed assets are rejected with a reason.
- Every avatar reports its actual capability level.
- A face-capable test avatar blinks and responds to all eight emotion channels.
- A speech-capable test avatar consumes timestamped viseme events; waveform-only mouth motion is reported as approximate.
- Windows CI compiles the Unreal plugin with the documented UE version before the feature is called build-verified.

## Current repository integration
The repository already contains an Unreal companion plugin, an eight-channel emotion contract, face-curve/morph-target mapping and gaze/body/speech parameter structures. These are reusable foundations, but they do not yet constitute a general avatar registry, arbitrary file importer, universal retargeter, or proven end-to-end MetaHuman pipeline. Keep this distinction explicit in release notes.
## Multi-user avatar profiles and owner presentation

Avatar choice is persisted per authenticated AutoMindAI account, not globally per installation. The local profile key must be an immutable internal user ID from the authentication system; never key preferences by display name, email text, or an unverified client-supplied role.

- Each account stores its own selected avatar profile ID, capability preference, expression/animation preferences, and last-known-good selection.
- On sign-in, load that account's profile. On sign-out or account switch, clear the active user's private presentation state before loading the next account. Never leak one user's avatar preference or private avatar files into another account.
- Store per-user preferences in the local database with account-scoped access controls. If cloud sync is enabled, encrypt data in transit and at rest and resolve conflicts by version/timestamp with a recoverable previous value.
- The installation owner is designated only during a trusted first-run ownership setup or by an authenticated owner recovery flow. Do not infer ownership from the first account that happens to log in on a shared device.
- The owner receives a distinct Owner presentation profile: the highest-quality avatar asset and visual configuration licensed and installed for this product, plus the highest safe rendering preset supported by the current hardware. This is a presentation entitlement, not a bypass of security, licensing, or hardware limits.
- Other users retain their own avatar choice and settings. They must not be silently switched to the owner's avatar. The owner may choose to share an avatar asset with them, but each account's selection remains independent.
- If the owner's preferred high-quality avatar cannot load or exceeds hardware limits, fall back to the last-known-good owner avatar and then a safe quality preset; do not crash or alter other accounts.
- Owner status and avatar selection are separate concepts: changing the owner's avatar does not transfer ownership, and changing account role does not overwrite that account's saved avatar preference.

### Multi-user acceptance tests
- User A selects Avatar A, signs out, and User B selects Avatar B; switching back restores A and B independently.
- A standard user cannot read or overwrite another account's avatar preference or owner-only profile.
- An authenticated owner receives the configured best-quality owner presentation profile; a non-owner never receives owner status from a local UI flag.
- A missing/corrupt owner avatar falls back without changing any other user's profile.
- Cloud sync conflict, offline login, account removal and backup restore preserve account boundaries.
- Automated tests cover account switching, authorization checks, persistence, rollback and corrupted profile data.

## Repository audit: prerequisites for multi-user implementation

The current source does not yet expose an authenticated AutoMindAI end-user identity or an owner-role service. The existing mechanisms must not be mistaken for either:

- `ProfileController` persists assistant and avatar settings in one installation configuration file. It has no authenticated account key, so its current avatar selection is installation-wide rather than per account.
- `CompanionServer` validates an ephemeral token issued to the local Unreal companion process. This authenticates the companion connection, not the human user, and carries no owner role.
- `avatar_quality_policy` selects a reversible quality tier from hardware and safety conditions. It is suitable as the hardware-safety ceiling, not as an owner authorization mechanism.

Consequently, do not implement per-user selection by adding an `isOwner` Boolean to QML, the companion payload, or a locally editable INI value. Such a flag would be client-controlled and would not establish ownership.

### Required host-side implementation order

1. Introduce a host-owned authentication boundary that returns an immutable internal account UUID only after successful authentication. UI display names, email strings, client payloads and Unreal process tokens are not identity keys.
2. Introduce an owner authorization service. Owner enrollment must be an explicit, authenticated setup/recovery operation; normal account creation and first login must not silently acquire ownership. Owner claims must be generated and checked by the host, never accepted from QML or Unreal.
3. Add a per-account avatar profile repository behind that identity boundary. Persist selected profile ID, quality preference, expression/animation preferences, last-known-good profile ID and schema version. Use atomic writes or transactional storage, OS-protected per-user data directories, and a recoverable backup.
4. Bind the active account to the application session. On logout, account change, authentication expiry or account deletion, stop applying the previous account's profile, clear transient presentation state, then load the newly authenticated account's profile.
5. Apply owner presentation as a preference, then clamp it through the existing hardware/thermal/battery/diagnostic safety policy. Owner status must never bypass hardware limits or asset licensing.
6. Keep the Unreal companion presentation-only. If it receives an account-scoped avatar selection, that selection must be sent by the authenticated host after account authorization; the companion must not choose or promote an owner account.

### Required tests before enabling the feature

- A and B have different stable account IDs and independent avatar preferences; logout/login restores the correct selection.
- An expired or missing authentication context cannot read or write an account profile.
- QML and Unreal payloads cannot grant owner status or change the active account identity.
- Only the host's owner authorization service can enable the owner presentation preference.
- A high owner quality request is reduced by the hardware safety ceiling during thermal pressure, battery saver and active vehicle diagnostics.
- Corrupt profile data falls back to last-known-good/default without overwriting another account's data.
- Profile writes survive process interruption and restore from backup.
- No account switch can briefly display the previous user's private avatar selection.

Implementation status: this audit is a source-backed design gate. The multi-user behavior is not yet implemented and must not be advertised as available until the host authentication boundary, profile repository and tests are merged and verified.

## Host identity boundary implementation status

The current branch now contains an initial C++ host-side identity boundary in `src/security/authenticated_principal.hpp`:

- `HostAuthenticationService` accepts claims only from an injected trusted `IAuthenticationProvider`, validates the immutable account UUID, session identifier and expiry, then issues an `AuthenticatedPrincipal`.
- The principal has no public/default constructor. UI and Unreal code cannot construct one from a display name or a client-supplied owner flag.
- `OwnerAuthorizationService` compares the authenticated account UUID with the owner UUID returned by an injected `IOwnerAccountStore`, and rejects expired sessions.
- `authenticated_principal_tests` covers invalid credentials, malformed account IDs, missing session IDs, expired sessions, owner/non-owner decisions and constructor access restrictions.

This is a tested domain boundary, not a complete production login system. The repository still needs a real identity-provider adapter and an OS-protected owner-account store. The owner store must not be backed by an editable INI/QML value. The account-scoped avatar profile repository, persistent storage adapter, logout/account-switch integration and Unreal host-session wiring are not implemented yet. Do not enable multi-user avatar selection until those pieces and their integration tests are complete.


## Account-scoped avatar profile repository implementation

The host core now has an `AvatarProfileRepository` keyed only by the authenticated immutable account UUID. It validates the principal on every read/write, rejects unsafe IDs and symlinked account directories, validates capability values, and writes through a temporary file followed by an atomic rename. The profile stores the selected avatar, capability preference, expression/animation toggles, and last-known-good avatar ID.

On Windows, `PlatformAvatarProfileProtector` uses current-user DPAPI to protect profile contents. Other platforms deliberately fail closed until a native secure-storage provider is implemented; the test protector is only a test double and must never be used in production. The repository does not yet switch the Qt UI or Unreal session to this store, and does not claim that cross-account lifecycle integration is complete.

Automated tests cover save/load, account isolation, invalid profile identifiers, and expired sessions. Additional production gates remain: multi-process write coordination, authenticated logout/account-switch invalidation, OS-specific permission/ACL review, crash-recovery testing, and end-to-end Windows application integration.


## Protected one-time owner enrollment

`ProtectedOwnerAccountStore` implements the host-side owner account store. The owner UUID is persisted only after an `IInitialOwnerEnrollmentAuthorizer` approves the trusted first-run/recovery proof. The record is protected by the configured OS-backed data protector and published with create-if-absent semantics; an existing owner record cannot be overwritten by a second account. The implementation rejects expired principals, malformed UUIDs, symlinked storage directories, malformed records, and unsupported/unprotectable data.

The enrollment authorizer is an integration boundary, not a finished identity or recovery provider. Production must implement it using a trusted local setup/recovery mechanism that is unavailable to QML and the Unreal companion. The current portable tests use a test-only identity protector and must not be used in production. Windows production protection uses the current Windows user's DPAPI through `PlatformAvatarProfileProtector`; cross-platform production protection remains fail-closed. Account logout/switch wiring and a secure recovery UX remain separate integration tasks.


## Secure profile and owner-store file I/O hardening

The repository implementation now uses exclusive temporary-file creation rather than fixed temporary names:
- Windows creates each temporary file with `CreateFileW(CREATE_NEW)`, writes through a live exclusive handle, and flushes before publication.
- POSIX creates each temporary file with `open(O_CREAT | O_EXCL, 0600)`, writes and fsyncs before publication.
- Avatar profile replacement remains atomic; owner enrollment remains create-once and cannot replace an existing owner record.
- Windows profile and owner directories receive a protected DACL granting full access only to the current Windows user SID and LocalSystem. POSIX private directories are restricted to owner-only permissions.
- Symlinked owner records and account profile directories are rejected. Owner-record lookup treats a dangling symlink as unsafe rather than as an uninitialized store.
- Regression tests cover concurrent profile writers, concurrent first-owner enrollment and account-directory symlink rejection.

Security boundary: Windows DPAPI and directory ACLs protect data from other Windows accounts. They do not isolate multiple AutoMindAI accounts that run under the same Windows logon; that isolation still depends on the authenticated host process and must be enforced at the application authorization boundary. The identity provider and account-session lifecycle remain integration work.

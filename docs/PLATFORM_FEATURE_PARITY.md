# Windows / Android Full Feature Parity Contract

## Product rule

AutoMindAI for Windows and Android is one product with one feature set, one domain model,
one assistant behavior contract, and one visual design system. A feature is not complete
until it is available and verified on both platforms.

The platforms may differ only at operating-system integration boundaries. A capability
must not be removed from one platform merely because its implementation is harder there.
If hardware or OS policy prevents an operation, the UI must explain the limitation and
offer the same supported fallback flow on both platforms.

## Architecture target

- **Shared domain and orchestration core (C++20):** conversation turns, provider routing,
  memory semantics, learning jobs, diagnostics domain logic, avatar emotion state,
  capability negotiation, settings schema, sync events, permissions-independent policies.
- **Shared service contracts:** versioned request/response DTOs and event names for chat,
  streaming, voice, memory, learning, diagnostics, avatar, updates, and device state.
- **Platform adapters:** Windows Qt/Win32 and Android JNI/Kotlin. Adapters own only OS
  facilities: audio capture/playback, camera, Bluetooth, USB/serial, OBD transport,
  notifications, background execution, secure key storage, file pickers, permissions,
  and device telemetry.
- **Shared presentation specification:** common navigation tree, component inventory,
  design tokens, typography, spacing, state model, accessibility labels, and interaction
  behavior. Qt Quick is the desktop reference implementation; Android must implement
  the same screen/component contract. Native widgets may be used only as adapters for
  OS-owned pickers, permissions, and system surfaces.
- **Transport:** WebSocket for client/server streaming and state events; gRPC only for
  internal service-to-service calls where required. Transport choice must not change
  user-visible behavior.

## Required feature parity matrix

| Capability | Windows | Android | Completion rule |
|---|---|---|---|
| Assistant chat | Required | Required | Same conversation contract, history, cancellation, errors, streaming |
| Cloud/local LLM routing | Required | Required | Same provider policy, fallback, model configuration semantics |
| Russian speech recognition | Required | Required | Same transcript contract; OS-specific capture adapter allowed |
| Speech synthesis / streaming | Required | Required | Same voice settings, interruption, queue and playback states |
| Conversation mood / emotions | Required | Required | Same shared analyzer and eight emotion weights; same avatar state |
| 3D avatar / face animation | Required | Required | Same asset/profile/animation contracts; capability-aware rendering fallback |
| User profile | Required | Required | Same fields, validation, import/export semantics |
| Memory | Required | Required | Same records, consent, search, revisions, deletion and recovery |
| Learning / training jobs | Required | Required | Same job lifecycle, queue, progress, cancellation and audit trail |
| Diagnostics / OBD-II | Required | Required | Same DTC/live-data/scan/report workflows; platform transport adapters |
| ECU / firmware tools | Required | Required | Same supported operations and safety checks; hardware availability may vary |
| Knowledge base | Required | Required | Same indexing, search, sources, citations and import/export |
| Backups / restore | Required | Required | Same backup format, encryption policy and recovery semantics |
| Settings | Required | Required | One schema and equivalent controls |
| Hardware monitoring | Required | Required | Common metrics contract; OS-specific collectors |
| Plugins / skills | Required | Required | Same plugin contract and permission model |
| Notifications / background tasks | Required | Required | Same events and user controls; OS scheduling differences documented |
| Updates / diagnostics reports | Required | Required | Same release channel, integrity checks and report format |
| Accessibility / localization | Required | Required | Same language coverage, labels, keyboard/touch alternatives |

## Non-negotiable invariants

1. No platform-specific duplicate business logic for a shared capability.
2. No feature may be marked complete based only on a screen or placeholder.
3. No silent feature degradation. Unsupported hardware is a capability state, not a missing
   feature; show why it is unavailable and expose an equivalent fallback.
4. Every user-visible operation has matching validation, loading, success, empty, offline,
   permission-denied, cancellation, and error states on both platforms.
5. The same account/profile and sync event schema must work across both platforms.
6. Existing avatar skeleton, anatomy, skin weights, and face pipeline remain preserved.
7. Legacy Android and desktop flows remain available during migration until parity gates pass.
8. UE 5.6 Editor/runtime and physical-device validation are tracked separately; they are
   never reported as passed when skipped.

## Verification gates

- **G1 — Contract:** shared DTO/schema and API compatibility tests pass.
- **G2 — Domain:** shared core tests cover the same behavior independent of OS.
- **G3 — Adapter:** Windows and Android adapter contract tests pass.
- **G4 — UI:** screen/component inventory and navigation parity tests pass.
- **G5 — Visual:** screenshots at agreed logical sizes, density/font scaling and themes are
  compared; intentional OS chrome is excluded and documented.
- **G6 — End-to-end:** the same scripted scenarios pass on Windows and Android.
- **G7 — Release:** both artifacts are built, signed as applicable, and smoke-tested.
- **G8 — Hardware:** device-specific functions are verified on representative real hardware.

A feature is **PARITY COMPLETE** only after all applicable gates pass on both platforms.
Otherwise it is **IN PROGRESS**, **BLOCKED**, or **SKIPPED** with a reason.

## Migration order

1. Freeze and version the shared contracts and feature registry.
2. Inventory existing Windows and Android features, APIs, screens and tests.
3. Extract domain behavior into the shared C++20 core; keep compatibility facades.
4. Add Android JNI bindings and Windows Qt bindings to the same core.
5. Unify settings, profile, memory, conversation, avatar and event schemas.
6. Port Android screens to the shared presentation/component specification.
7. Add missing platform adapters without duplicating domain logic.
8. Run contract, unit, UI, visual and end-to-end parity gates.
9. Remove legacy implementations only after verified parity and rollback coverage.

## Current baseline (2026-12-20)

- Windows has a Qt Quick application and a substantial C++20 domain/core library.
- Android currently has a native Kotlin Activity and Android-specific service/client code.
- PR #365 established the shared Qt Quick design-system foundation and is merged.
- PR #369 adds Android theme-token alignment and a theme parity test; it remains open.
- PR #370 adds the Android dashboard; it remains open and does not establish full feature parity.
- PR #371 adds an Android lexical mood estimator; it remains open.
- PR #372 adds a separate QML-side mood heuristic for Windows; it remains open.
- The Android and Windows mood estimators are currently different implementations. They must
  be replaced by one shared analyzer contract/implementation before emotion parity is complete.

This baseline is an inventory, not a claim that parity has been achieved.

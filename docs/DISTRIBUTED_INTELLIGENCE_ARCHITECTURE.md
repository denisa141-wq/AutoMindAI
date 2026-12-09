# AutoMindAI Distributed Intelligence — architecture v1

Status: architecture baseline for implementation. This document does not claim that cross-device synchronization is already implemented.

## Goal

Windows, Android and future AutoMindAI installations form one user-controlled knowledge system. Devices can work offline, record observations locally, exchange approved knowledge and resume synchronization without losing data.

## Existing foundations

The repository already contains local knowledge/memory, semantic retrieval, memory reconciliation, data-governance consent, controlled-learning components, and a Qt WebSocket companion channel used by the Unreal companion. The companion channel is scoped to avatar/speech lifecycle messages and must not be overloaded as the durable knowledge-sync protocol. The new subsystem reuses governance and knowledge abstractions where appropriate and introduces a separate versioned sync service.

## Components

- DeviceIdentity: stable installation ID, generated key pair, platform, app/schema versions and capabilities.
- DeviceRegistry: paired devices, last-seen time, revocation state and permitted scopes.
- LocalChangeJournal: append-only changes with globally unique event IDs, device ID, monotonic local sequence, schema version, timestamp and content hash.
- Outbox / Inbox: durable SQLite queues. A change is acknowledged only after the receiving side commits it.
- SyncCoordinator: push/pull orchestration, cursor management, retries with exponential backoff and jitter, resumable transfer, bandwidth limits and offline detection.
- KnowledgeExchange: exports only records whose scope and consent permit sharing; imports incoming records as candidates until validated.
- KnowledgeReview: provenance, duplicate/conflict detection, trust status, human review and promotion into confirmed knowledge.
- LearningCoordinator: prepares approved training examples or local model updates. It never silently changes model weights or safety policy.
- AttachmentTransfer: chunked transfer for logs, documents, audio/video and diagnostic artifacts; SHA-256 verification before use.
- SyncServer: authenticated REST API, device registry, PostgreSQL metadata store and optional object storage for large encrypted artifacts.
- Observability: per-device sync health, queue depth, last successful sync, rejected records and actionable errors.

## Data flow

1. A device creates a local observation or knowledge candidate.
2. The record is committed locally and receives a journal event. The UI shows local_only / pending_sync.
3. The exporter checks ownership, sharing scope, consent and data classification. Private chat, credentials, personal identifiers and raw vehicle/customer data are excluded unless the user explicitly selects an allowed export.
4. The sync coordinator uploads the event using an idempotency key. The server verifies device authorization, schema, size, hash and sequence.
5. The server stores the event and acknowledges its event ID. The sender marks it synced but does not delete the local source.
6. Other paired devices pull changes after their durable cursor. The receiver verifies the hash and schema, writes to its inbox, and acknowledges only after durable commit.
7. Imported knowledge is stored as an untrusted candidate with complete provenance. Duplicate/conflict analysis may suggest a merge, but does not mutate confirmed knowledge automatically.
8. Only after review or a deterministic trusted rule does the candidate become shared confirmed knowledge and enter semantic indexing.
9. Learning examples are built only from approved knowledge and explicit model-training consent. Model artifacts are versioned, evaluated and can be rolled back.

## Trust states

local_only -> pending_sync -> synced -> received_unreviewed -> validated -> confirmed

Alternative terminal states: rejected, quarantined, revoked. A checksum match proves transfer integrity, not factual correctness. A record's source device, original author/source, capture time, software version, vehicle/ECU context, validation method and review history must remain attached.

## Conflict handling

- Event IDs are globally unique; repeated delivery is a no-op.
- Per-device sequence numbers detect gaps; server cursors are opaque and durable.
- Concurrent edits are preserved as separate revisions. No last-write-wins for technical knowledge.
- The reconciler proposes duplicate/update/conflict outcomes; existing explicit-confirmation semantics remain mandatory.
- Revocation/tombstone events propagate to all devices. Audit retention may preserve a tombstone without retaining deleted content.
- Device clock is informational only; ordering uses server receipt and per-device sequence / causal metadata.

## Knowledge categories and scopes

Every record has a category (diagnostic_case, repair_outcome, technical_document, ecu_metadata, calibration_analysis, assistant_preference, training_example), owner, visibility (private, selected_devices, all_paired_devices), sensitivity class, source provenance and consent requirements. Raw customer/vehicle identifiers default to private. Share normalized, minimized technical facts by default rather than entire customer records or full diagnostic dumps.

## Learning model

Phase 1 shares curated knowledge records and evaluation results; it does not federate raw conversations or train model weights across phones. Phase 2 may add opt-in federated learning for compatible local models: signed model manifests, fixed architecture/version, secure aggregation, minimum cohort size, differential privacy where appropriate, poisoning/outlier detection, held-out evaluation, rollback and explicit per-device consent. Federated updates are proposals until centrally evaluated. No remote update may disable safety checks or change permissions.

## Platform strategy

- Windows: C++20 core and Qt desktop UI; SQLite local journal and outbox.
- Android: **minimum supported version Android 8.0 Oreo (API level 26)**. Native Kotlin application shell and Android Keystore for device keys; reuse portable C++20 domain logic through a narrow JNI bridge only where it reduces duplicated logic. Android UI, permissions, storage and lifecycle remain native. All Android dependencies and SDK APIs must remain compatible with API 26; newer APIs require runtime capability checks and fallbacks. Background synchronization must respect Android 8 background-execution limits and use a supported scheduled-work/foreground-work strategy. Support arm64-v8a and, where dependencies permit, armeabi-v7a devices. A 2D avatar fallback is required on weaker devices; Unreal/3D rendering is capability-gated and must not block diagnostics or synchronization.
- Server: versioned REST API for durable sync, WebSocket only for optional low-latency notifications, PostgreSQL for metadata/events, object storage for large encrypted artifacts.
- Transport: HTTPS/TLS for sync; never expose an unauthenticated listener on the public network. Local LAN discovery is optional and must still use authenticated encrypted transport.

## Delivery stages

1. Contract and threat model; schema versioning and event envelope.
2. Portable C++ journal, event validation, idempotency and cursor logic with deterministic tests.
3. Windows SQLite outbox/inbox and sync client.
4. Server API, PostgreSQL persistence, device pairing and revocation.
5. Android 8.0+ pairing, local queue, sync client and JNI/shared-domain integration; verify on API 26 and a current Android release.
6. Knowledge review UI, provenance display, conflict resolution and attachment transfer.
7. Optional federated-learning research prototype, disabled by default until security and evaluation gates pass.

## Acceptance criteria

- Two devices can create independent offline events, reconnect, exchange each event exactly once logically, and converge without losing either event.
- Replayed, reordered, duplicated, oversized, malformed or unsupported-version messages are rejected or safely deduplicated.
- Interrupted transfers resume from the last durable cursor.
- Revoked devices cannot push or pull after revocation takes effect.
- Private records never enter the shared queue without explicit consent.
- Imported knowledge remains untrusted until review/validation.
- Conflicts preserve both revisions; no silent overwrite.
- All sync state survives application restart and power loss at transaction boundaries.
- CI tests cover protocol, persistence, retry, cursor gaps, revocation, conflict, consent and hash verification.
- Android installation and core workflows work on API 26 without relying on APIs introduced after Android 8.0; newer optional features degrade gracefully.

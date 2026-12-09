# AutoMindAI distributed sync — security and privacy baseline

> **Implementation status:** the C++ inbox now has a fail-closed verifier boundary. A default-constructed SyncInbox rejects all events because no trusted verifier is configured. A configured verifier must independently validate JSON syntax, calculate SHA-256 over protocol-defined canonical payload bytes, verify the sender signature against a paired device key, and authorize the referenced consent against an authoritative account/device/scope record. The repository does not yet provide a production verifier backed by a cryptographic library, canonical JSON implementation, consent database/service, or device-key registration. The inbox now retains a shared reference to its configured verifier, avoiding a dangling verifier pointer when the caller releases its own reference. The test verifier is a test double and is not suitable for production. The inbox also remains in-memory only. Do not connect this prototype to a network endpoint or use it as the final import authorization boundary until production adapters and integration tests exist.

## Threat model

Assume a device may be lost, stolen, rooted, compromised by malware, offline for long periods, or running an old client. Networks may be hostile. A paired device may be revoked while offline. Incoming knowledge, documents, logs and model updates are untrusted input.

## Required controls

1. Pairing: QR/code challenge with short expiry, one-time use, proof of possession of a device-generated key, user-visible device name/platform and explicit approval from an already trusted session.
2. Device keys: generate non-exportable private keys in Windows CNG/DPAPI-backed storage or Android Keystore where available. Never hard-code or sync private keys.
3. Transport: TLS with normal certificate and hostname validation. No plaintext fallback. LAN sync uses the same authenticated encrypted protocol.
4. Tokens: short-lived access tokens, scoped to device and account; refresh-token rotation; revoke on device removal or suspicious activity.
5. Authorization: server checks account, device, resource scope and operation on every request. Client-side checks are not a security boundary.
6. Consent: separate opt-in for memory sharing, technical knowledge sharing, raw attachment sharing, telemetry and model training. Revocation prevents future exports and schedules propagation of deletion/tombstone events according to retention policy.
7. Data minimization: private conversations, credentials, personal/customer identifiers and raw vehicle identifiers are excluded by default. Share normalized technical findings with source provenance wherever possible.
8. At rest: encrypt sensitive local databases and attachment caches; use OS-managed keys. Server database/object storage encryption is mandatory.
9. Integrity: canonical payload hash, per-chunk hashes, event signatures or authenticated transport binding, schema validation and replay protection.
10. Isolation: imported records and attachments enter quarantine/unreviewed state. Never execute imported scripts, plugins, firmware or calibration files automatically.
11. Audit: record pairing, revocation, exports, imports, consent changes, rejected events and model artifact promotion without logging secrets or raw sensitive payloads.
12. Recovery: revoke a lost device, rotate credentials, preserve event history and restore from encrypted backups. A device cannot re-enroll itself after revocation without fresh user approval.

## Knowledge poisoning and model safety

A technically plausible record can still be wrong or malicious. Store provenance and confidence separately from content. Require independent evidence or user review before promotion to confirmed knowledge. Detect bursts, duplicate spam, contradictory claims and anomalous device behavior. A model update must include origin, architecture, base-model hash, training-data manifest, evaluation report and rollback artifact. Require signed artifacts and a minimum evaluation gate. Do not accept a model update from an individual phone as authoritative.

## Privacy defaults

- Sync preferences and assistant profile settings may sync to the user's paired devices.
- Knowledge records sync only according to the selected scope and applicable consent.
- Raw diagnostic logs, customer records, audio, video, photos and ECU/firmware binaries remain local unless the user explicitly selects the item for transfer.
- Model-training consent is separate from knowledge-sharing consent.
- Disabling sync pauses transfers but does not erase local data.
- Removing a device revokes access; it does not silently delete the user's source records on other devices.

## Security acceptance tests

- Expired/replayed pairing challenges fail.
- Revoked device tokens fail immediately after revocation propagation.
- A device cannot request another device's private scope.
- Missing consent blocks export even if the UI attempts to enqueue an event.
- Hash mismatch, invalid signature, malformed JSON, unsupported schema and oversized payload are rejected.
- Replayed event IDs do not create duplicate knowledge.
- Imported files are not opened or executed before validation.
- Credentials and private keys never appear in logs, exported records or repository files.

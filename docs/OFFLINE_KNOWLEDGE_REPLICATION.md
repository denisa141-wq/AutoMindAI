# Offline knowledge replication — implementation slice 1

This slice reuses the existing LocalKnowledgeStore, memory repository contracts,
sync event envelope and fail-closed security verifier. It does not create a second
knowledge database or RAG subsystem.

## Implemented
- DurableSyncQueue is a persistent local outbox for already-signed sync events.
- It stores a device-bound monotonic sequence and pending events on disk.
- Acknowledged events are removed only after remote durable acceptance; sequence
  numbers remain monotonic after acknowledgement.
- Recovery validates file header, device identity, bounds, event ordering, payload
  digest, JSON, sender signature and consent through the injected verifier.
- Writes use a temporary file and atomic replacement. Failed writes roll back
  in-memory state. One process/writer per device is required.

## Integration boundary
The existing LocalKnowledgeStore remains the offline read/write knowledge database.
The queue is the durable transport outbox. A future adapter must serialize approved
knowledge changes into signed SyncEvent values and enqueue them. Server-delivered
events need a durable inbox and must be applied through existing reconciliation.

## Not yet production-complete
This commit does not claim cloud synchronization is operational. A production
REST client/server, paired-device key lifecycle, OS keystore integration, encrypted
local database, durable server inbox, transactional event application, remote cursor,
acknowledgement endpoints and end-to-end network tests are still required.
The current SyncInbox remains an in-memory prototype. Do not enable live trading or
treat this queue alone as a complete distributed consistency solution.

## Safety invariants
- No private signing key or exchange credential is stored in this queue.
- Imported knowledge remains untrusted and must pass provenance/reconciliation policy.
- Network delivery is at-least-once; event IDs and server-side transactional
  idempotency are required to prevent duplicate application.
- Trading execution leases/fencing tokens are a separate subsystem and are not
  provided by this knowledge queue.

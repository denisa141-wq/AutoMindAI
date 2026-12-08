# AutoMindAI 0.12.0 — local memory and knowledge storage

## Purpose

This milestone adds a persistent local store that can hold two explicit record
classes: `Memory` (user-approved facts/preferences) and `Knowledge` (reference
material imported or entered by the user). It is deliberately independent of
conversation generation. Nothing is silently extracted from chat history.

## API

- `LocalKnowledgeStore(path)` selects a local database file. The API supports
  independent stores: instantiate one file for approved Memory records and a
  separate file for Knowledge records when physical separation is required.
  The record kind is still stored and validated in each file.
- `load()` validates and loads the versioned file. A missing file is a valid
  empty store; malformed files return an error and are not silently erased.
- `upsert(record)` inserts or replaces a record and persists it.
- `erase(id)` removes a record and persists the change.
- `search(query, limit)` ranks keyword matches in title, tags, and content.
- `records()`, `size()`, and `path()` expose read-only state.

## File safety

The file has a magic header and format version, length-prefixed UTF-8 fields,
record-count and field-size limits, a 256 MiB total size limit, and validation
on load. Writes go to a temporary file before replacement. A fallback backup
rename is used on platforms where replacement rename is not supported. Failed
writes roll back the in-memory mutation.

## Privacy and consent

The store does not decide what deserves remembering. The application must ask
for user consent before writing a Memory record. The desktop application stores these files under the current user's writable
Qt application-data directory (the same root used for chat history), not beside
the executable or relative to the selected INI configuration file. On upgrade,
legacy `data/memory.bin` and `data/knowledge.bin` files beside the selected INI
file are copied into the new location only when the destination is absent. Each
copy is loaded and validated before use. Legacy files are deliberately retained
as a recovery copy; an existing destination is never overwritten.
No encryption, cloud synchronization, automatic extraction, or multi-process
locking is included in this milestone. Do not store credentials or secrets.

## Upgrade migration

The desktop controller calls `migrate_store_file` independently for Memory and
Knowledge before opening either store. First launch with no legacy files is a
no-op. A valid legacy file is copied, then validated by `LocalKnowledgeStore`.
If validation fails, the incomplete destination is removed and the legacy source
is retained. If the destination already exists, it is validated and left
untouched. A failed migration stops initialization with a visible status error.
The legacy files are not automatically deleted; remove them only after a
separate verified backup/cleanup step.

## Search limits

Search is lexical keyword ranking, not semantic/vector search. ASCII terms are
case-insensitive. Non-ASCII UTF-8 tokens are preserved but case-folding is not
implemented yet. Ranking weights title matches more than tags, and tags more
than body matches.

## Desktop memory management (0.28.0 work in progress)

The desktop controller exposes a read-only memory list/search API and
explicitly gated create/update/delete operations. The `Память ассистента` page
shows only records from the separate `memory.bin` store; Knowledge records are
not editable through this page. Search uses the local indexed keyword search.

Creating or editing a record requires the UI to invoke the save operation with
an explicit approval flag. Deletion likewise requires a separate confirmation
flag and a confirmation dialog. The controller rejects missing IDs, attempts
to edit/delete non-Memory records, empty fields, oversized input, and calls
without consent. Changes are persisted by `LocalKnowledgeStore` under the
user's application-data directory. Messages containing a conservative explicit phrase such as "запомни, что",
"я предпочитаю", "учитывай, что", "remember that", or "I prefer" can create
an in-session review candidate. Candidates are shown separately from saved
records and are never written automatically. The user must choose Approve or
Reject. Approval runs duplicate/update reconciliation; duplicates leave the
existing record unchanged, while creates/updates append a revision to
`memory_revisions.log` before the store is changed. If the target record has
changed since the proposal was created, approval is rejected and the candidate
remains available for review. Pending candidates are held only in memory for
the current application session and are discarded on exit; no chat message is
silently saved as a memory.

## Next work

A later milestone can add a document importer, chunking, semantic embeddings,
vector/hybrid retrieval, provenance, and a retrieval interface for the
conversation engine. Those features are not represented as complete here.

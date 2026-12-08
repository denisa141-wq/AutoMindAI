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
the executable or relative to the selected INI configuration file.
No encryption, cloud synchronization, automatic extraction, or multi-process
locking is included in this milestone. Do not store credentials or secrets.

## Search limits

Search is lexical keyword ranking, not semantic/vector search. ASCII terms are
case-insensitive. Non-ASCII UTF-8 tokens are preserved but case-folding is not
implemented yet. Ranking weights title matches more than tags, and tags more
than body matches.

## Next work

A later milestone can add a document importer, chunking, semantic embeddings,
vector/hybrid retrieval, provenance, and a retrieval interface for the
conversation engine. Those features are not represented as complete here.

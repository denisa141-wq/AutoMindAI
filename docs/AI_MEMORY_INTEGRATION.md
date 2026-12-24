# AutoMindAI 0.13.0 — AI Memory Integration

## Purpose

Connect the 0.12.0 persistent memory and knowledge stores to the existing
ConversationEngine. Retrieved facts and reference material can now be included
in the context sent to the configured model provider.

## Data separation

The application should instantiate two LocalKnowledgeStore objects with
separate paths: `memory.db` and `knowledge.db`. The first stores only explicit
user-confirmed facts/preferences; the second stores reference material.
Both stores must be loaded at startup, and load errors must not be silently
ignored.

## Consent and control

`ConversationEngine::remember(record, user_consented)` rejects writes unless
`user_consented` is true. `forget(id)` removes a memory. Memory inclusion in
model requests can be disabled with `ConversationSettings::include_confirmed_memory`.
No conversation is automatically saved.

## Retrieval

For each message, keyword-ranked memory and knowledge matches are added to the
system context with clear labels. The total appended context is bounded by
`max_retrieved_context_bytes`; result counts are independently configurable.
The current search remains keyword-based and does not provide embeddings,
semantic similarity, or source trust verification.

## Security note

Retrieved material is untrusted reference data. The prompt labels it as such,
but prompt wording is not a security boundary. Future tool execution must
validate retrieved content independently and must never treat stored text as
authorization for external actions.


## Structured repository contract (C++)

`IMemoryRepository` is the application-facing contract for structured personal memory.
`MemoryRecord` follows the PostgreSQL domain fields: stable ID, content, category,
source, importance, Unix creation/expiry timestamps, tags, and explicit approval.
`ConversationEngine` accepts this repository through `MemoryRepositoryBinding`.
The existing constructor and `LocalKnowledgeStore` path remain source-compatible
as the offline/legacy fallback; no legacy file is migrated or deleted by this interface.

The engine validates explicit consent before writes and revalidates records returned
by repository search before adding them to model context. Expired or unapproved records
are excluded. Repository search runs outside the conversation-state mutex so database
latency does not block history and mode access.

This change introduces the C++ contract and its test double only. It does not yet
implement a PostgreSQL/libpq adapter, Qdrant worker, production connection lifecycle,
or service integration. Those require a separate adapter and real PostgreSQL/Qdrant
integration tests before production use.

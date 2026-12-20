# Semantic memory — 0.16.0

## Data flow

1. Load confirmed records from `LocalKnowledgeStore`.
2. Construct an `IEmbeddingProvider` implementation (local model or approved service).
3. Call `SemanticMemory::rebuild()` to generate vectors.
4. For a new confirmed memory, save it first, then call `index_record()`.
5. Search returns ranked records and review hints only.

## Safety and correctness

Embeddings are model-dependent. A production index must not mix vectors from different
embedding models or dimensions. Rebuild the full index after changing provider/model.

`PossibleDuplicate` and `PossibleConflict` are heuristic labels based on cosine similarity.
Similarity alone cannot establish that two facts are duplicates or contradictory.
The application must present both source statements and obtain user approval before any
change to persistent memory.

The vector index is a cache. `LocalKnowledgeStore` remains the source of truth.


## OpenAI-compatible embedding adapter

`OpenAICompatibleEmbeddingProvider` implements the existing `IEmbeddingProvider`
contract through the configured `IHttpTransport`. It calls the provider's
`/embeddings` endpoint and validates the response shape, vector dimensions,
finite numeric values, input size and response size. Loopback HTTP is allowed;
non-loopback endpoints require HTTPS and an API key. The adapter does not
download or select a model.

The adapter is a provider implementation, not yet an application integration.
The desktop `ConversationEngine` still uses lexical retrieval unless a
caller explicitly constructs and connects a semantic/vector retrieval path.
The configured embedding model must be installed and tested separately.

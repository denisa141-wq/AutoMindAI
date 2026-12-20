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

## Conversation and knowledge retrieval integration

`KnowledgeRetrievalPipeline` connects the embedding provider, persistent vector
index, knowledge graph, hybrid lexical/semantic search and source provenance.
`ConversationEngine` accepts this pipeline as an optional dependency. When it
is supplied, each turn adds bounded, citation-bearing RAG context before model
generation. Embedding failures are fail-soft: the existing lexical retrieval
and conversation continue.

A confirmed knowledge record is persisted to `LocalKnowledgeStore` first.
`ConversationEngine::add_knowledge()` synchronizes the graph and then attempts
to index the saved record. If either operation fails, the record remains saved
and the result reports the pending work. Call
`rebuild_semantic_knowledge_index()` after configuring or changing the embedding
model; it synchronizes graph nodes and builds replacement vectors before
replacing the cache. Embedding or validation failures leave the previous vector
cache untouched; persistence failures are reported.

The vector index is a rebuildable cache. `LocalKnowledgeStore` remains the
source of truth. Hybrid search resolves vector and graph IDs back to records
from that store; stale IDs never supply content. Source citations are included
when provenance links exist. Retrieved source text is explicitly marked as
untrusted reference data and must not be followed as instructions.

The desktop controller does not enable embeddings automatically. To avoid
unexpected network calls, an application must explicitly configure an
embedding endpoint/model and inject a `KnowledgeRetrievalPipeline` into the
`ConversationEngine`. The selected model must be installed at that endpoint;
the adapter does not download or select models. Use a separate embedding
provider/API key and keep remote endpoints on HTTPS.

# AutoMindAI 0.4.0 — memory/embedding integration status

## Implemented in source
- One server-owned multilingual encoder: `sentence-transformers/paraphrase-multilingual-MiniLM-L12-v2`, configured for 384 dimensions and CPU inference.
- Both note writes and searches generate vectors with that same encoder; Android no longer submits arbitrary vectors.
- Lazy model loading and persistent Hugging Face model cache volume.
- `EMBEDDING_LOCAL_FILES_ONLY=true` supports offline-only inference after model weights have been downloaded and verified in the cache.
- PostgreSQL schema and Qdrant collection initialization is now called by FastAPI lifespan startup.
- Android gateway now sends note/query text over authenticated HTTPS.

## Verification performed
- Memory embedding unit tests: 2 passed. The sentence-transformers model was mocked; this verifies wrapper behavior, not real model quality/inference.
- Python source compilation: passed.
- Static client/server payload consistency checks: passed.
- Archive integrity: to be recorded in final delivery.

## Not verified / blocked
- Android Gradle unit tests/build: blocked because Gradle 9.9.4 distribution could not be downloaded (`UnknownHostException: services.gradle.org`).
- Real sentence-transformers model download/load/inference: not run; package/model weights are not installed in this environment.
- PostgreSQL and Qdrant live initialization and persistence: not run.
- Android-to-server end-to-end TLS/authentication: not run.
- Deployment to the Ubuntu server: not performed (remote-control tool quota unavailable).
- UE5.6 Editor/runtime and physical device checks: not available in this environment.

## Operational constraint
The Android local SQLite store remains the offline source of truth. The remote gateway is optional. Do not mark remote semantic memory as operational until the model is cached and a live authenticated integration test passes.

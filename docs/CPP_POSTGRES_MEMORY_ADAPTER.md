# C++ PostgreSQL memory adapter

The optional C++ adapter implements the existing `IMemoryRepository` contract using
libpq. Enable it with `-DAUTOMINDAI_ENABLE_POSTGRES=ON`; the default portable build
does not require PostgreSQL development headers.

PostgreSQL remains the canonical structured-memory store. Every write, delete, and
expiry cleanup updates the memory-index outbox in the same transaction. The outbox
is intentionally not consumed by this adapter; a separate worker will deliver events
to Qdrant with per-memory ordering and idempotent retries.

Each repository operation opens and closes its own libpq connection. This avoids
sharing non-thread-safe connection state across callers. SQL values use
`PQexecParams`; query text is fixed and no credentials or raw database errors are
logged. Loopback connections may use plaintext for local development and CI.
Remote connections require a trusted `ssl_root_cert` and use certificate plus
hostname verification (`sslmode=verify-full`). Remote TLS without server identity
verification is rejected; plaintext is allowed only for loopback development/CI.

The adapter validates consent and record fields before persistence, filters expired
and unapproved rows during retrieval, and bounds search results. The legacy
`LocalKnowledgeStore` remains unchanged and is not migrated or deleted.

The dedicated PostgreSQL 16 GitHub Actions workflow runs the C++ integration
executable against a live service. This does not constitute a production deployment
or Qdrant synchronization worker.

-- AutoMindAI migration 2: durable PostgreSQL -> Qdrant index outbox.
BEGIN;
CREATE TABLE IF NOT EXISTS automindai_memory_index_outbox (
    event_id BIGSERIAL PRIMARY KEY,
    memory_id VARCHAR(64) NOT NULL,
    operation VARCHAR(8) NOT NULL CHECK (operation IN ('upsert','delete')),
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    available_at TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    locked_until TIMESTAMPTZ,
    attempts INTEGER NOT NULL DEFAULT 0 CHECK (attempts >= 0),
    processed_at TIMESTAMPTZ,
    last_error VARCHAR(160)
);
CREATE INDEX IF NOT EXISTS idx_automindai_memory_index_outbox_pending
    ON automindai_memory_index_outbox(available_at,event_id)
    WHERE processed_at IS NULL;
INSERT INTO automindai_schema_migrations(version) VALUES (2)
ON CONFLICT (version) DO NOTHING;
COMMIT;

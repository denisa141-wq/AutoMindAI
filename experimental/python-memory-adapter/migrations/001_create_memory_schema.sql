-- AutoMindAI PostgreSQL schema, migration version 1.
BEGIN;
CREATE TABLE IF NOT EXISTS automindai_schema_migrations (
    version INTEGER PRIMARY KEY,
    applied_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE TABLE IF NOT EXISTS automindai_memories (
    memory_id VARCHAR(64) PRIMARY KEY,
    content VARCHAR(8000) NOT NULL,
    category VARCHAR(48) NOT NULL,
    source VARCHAR(48) NOT NULL,
    importance DOUBLE PRECISION NOT NULL CHECK (importance BETWEEN 0 AND 1),
    created_at DOUBLE PRECISION NOT NULL CHECK (created_at >= 0),
    expires_at DOUBLE PRECISION NULL,
    tags JSONB NOT NULL DEFAULT '[]'::jsonb,
    user_approved BOOLEAN NOT NULL DEFAULT FALSE,
    CHECK (expires_at IS NULL OR expires_at > created_at)
);
CREATE INDEX IF NOT EXISTS idx_automindai_memories_expiry ON automindai_memories(expires_at);
CREATE INDEX IF NOT EXISTS idx_automindai_memories_importance_created ON automindai_memories(importance DESC, created_at DESC);
INSERT INTO automindai_schema_migrations(version) VALUES (1) ON CONFLICT (version) DO NOTHING;
COMMIT;

#!/usr/bin/env python3
"""Regression checks for atomic local note deletion + memory tombstone enqueue."""
from pathlib import Path
import sqlite3
import unittest

ROOT = Path(__file__).resolve().parents[2]
STORE_PATH = ROOT / "android/app/src/main/java/com/automindai/knowledge/KnowledgeNoteStore.kt"
ACTIVITY_PATH = ROOT / "android/app/src/main/java/com/automindai/knowledge/KnowledgeLibraryActivity.kt"
WORKER_PATH = ROOT / "android/app/src/main/java/com/automindai/knowledge/MemorySyncWorker.kt"


class Stage29SourceContractTests(unittest.TestCase):
    def test_delete_owns_single_transaction(self):
        source = STORE_PATH.read_text(encoding="utf-8")
        start = source.index("fun delete(id: Long, deletedAt:")
        end = source.index("fun search(query: String)", start)
        method = source[start:end]
        self.assertIn("db.beginTransaction()", method)
        self.assertIn("db.query(", method)
        self.assertIn("db.delete(TABLE_NOTES", method)
        self.assertIn('enqueue(db, metadata.second, "delete"', method)
        self.assertIn("db.setTransactionSuccessful()", method)
        self.assertIn("db.endTransaction()", method)
        self.assertNotIn("fun enqueueDelete(", source)

    def test_success_ack_marks_exact_revision_as_synced_inside_transaction(self):
        source = STORE_PATH.read_text(encoding="utf-8")
        start = source.index("fun markSyncComplete(event: PendingMemorySync)")
        end = source.index("fun markSyncFailed(", start)
        method = source[start:end]
        self.assertIn("db.beginTransaction()", method)
        self.assertIn("val removed = db.delete(\"memory_sync_queue\"", method)
        self.assertIn("if (removed == 1 && event.operation == \"upsert\")", method)
        self.assertIn("put(COLUMN_SYNCED_UPDATED_AT, event.updatedAt)", method)
        self.assertIn("db.endTransaction()", method)

    def test_v4_additive_schema_extension_preserves_user_version_and_note_data(self):
        legacy = sqlite3.connect(":memory:")
        try:
            legacy.executescript("""
                CREATE TABLE knowledge_notes(
                    id INTEGER PRIMARY KEY,
                    title TEXT NOT NULL,
                    body TEXT NOT NULL,
                    updated_at INTEGER NOT NULL,
                    remote_device_id TEXT NOT NULL DEFAULT '',
                    remote_note_id TEXT NOT NULL DEFAULT '',
                    sync_uuid TEXT NOT NULL DEFAULT ''
                );
                PRAGMA user_version = 4;
                INSERT INTO knowledge_notes(title, body, updated_at, sync_uuid)
                    VALUES ('Retained v4', 'Still readable by Stage28', 900, 'v4-uuid');
            """)
            legacy.execute("BEGIN")
            columns = {row[1] for row in legacy.execute("PRAGMA table_info(knowledge_notes)")}
            if "synced_updated_at" not in columns:
                legacy.execute("ALTER TABLE knowledge_notes ADD COLUMN synced_updated_at INTEGER NOT NULL DEFAULT 0")
            legacy.execute(
                "CREATE INDEX IF NOT EXISTS notes_sync_backfill_idx "
                "ON knowledge_notes(remote_device_id, synced_updated_at, updated_at, id) WHERE sync_uuid <> ''"
            )
            legacy.commit()
            self.assertEqual(4, legacy.execute("PRAGMA user_version").fetchone()[0])
            self.assertEqual(
                ('Retained v4', 'Still readable by Stage28', 0),
                legacy.execute("SELECT title, body, synced_updated_at FROM knowledge_notes WHERE sync_uuid='v4-uuid'").fetchone(),
            )
            legacy.execute("SELECT title FROM knowledge_notes")
        finally:
            legacy.close()

    def test_activity_no_longer_enqueues_tombstone_separately(self):
        source = ACTIVITY_PATH.read_text(encoding="utf-8")
        self.assertIn("store.delete(note.id)", source)
        self.assertNotIn("store.enqueueDelete(note)", source)

    def test_schema_upgrade_adds_non_destructive_sync_marker(self):
        source = STORE_PATH.read_text(encoding="utf-8")
        self.assertIn("const val DATABASE_VERSION = 4", source)
        self.assertIn("override fun onOpen(db: SQLiteDatabase)", source)
        self.assertIn("db.beginTransaction()", source)
        self.assertIn("ensureNoteColumn(db, COLUMN_SYNCED_UPDATED_AT, \"INTEGER NOT NULL DEFAULT 0\")", source)
        self.assertIn("notes_sync_backfill_idx", source)

    def test_worker_backfills_only_after_consent_check_and_before_reading_queue(self):
        source = WORKER_PATH.read_text(encoding="utf-8")
        consent = source.index("if (!MemorySyncWorkScheduler.isEnabled(context)) return Result.success()")
        backfill = source.index("store.enqueueMissingLocalNotesForSync()")
        read_queue = source.index("store.pendingSync(")
        self.assertLess(consent, backfill)
        self.assertLess(backfill, read_queue)

    def test_backfill_is_insert_only_for_unqueued_local_notes(self):
        source = STORE_PATH.read_text(encoding="utf-8")
        start = source.index("fun enqueueMissingLocalNotesForSync(limit: Int = 50)")
        end = source.index("fun nextSyncRetryAt()", start)
        method = source[start:end]
        self.assertIn("INSERT OR IGNORE INTO memory_sync_queue", method)
        self.assertIn("note.$COLUMN_REMOTE_DEVICE_ID = ''", method)
        self.assertIn("note.$COLUMN_SYNC_UUID <> ''", method)
        self.assertIn("note.$COLUMN_SYNCED_UPDATED_AT < note.$COLUMN_UPDATED_AT", method)
        self.assertIn("NOT EXISTS", method)
        self.assertIn("limit.coerceIn(1, 200)", method)
        self.assertIn("LIMIT ?", method)


class Stage29SqliteAtomicityTests(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.db.executescript("""
            CREATE TABLE knowledge_notes(
                id INTEGER PRIMARY KEY,
                title TEXT NOT NULL DEFAULT '',
                body TEXT NOT NULL DEFAULT '',
                updated_at INTEGER NOT NULL DEFAULT 0,
                remote_device_id TEXT NOT NULL DEFAULT '',
                sync_uuid TEXT NOT NULL DEFAULT '',
                synced_updated_at INTEGER NOT NULL DEFAULT 0
            );
            CREATE TABLE memory_sync_queue(
                note_uuid TEXT PRIMARY KEY,
                operation TEXT NOT NULL CHECK(operation IN ('upsert','delete')),
                title TEXT NOT NULL DEFAULT '',
                body TEXT NOT NULL DEFAULT '',
                updated_at INTEGER NOT NULL,
                attempts INTEGER NOT NULL DEFAULT 0,
                last_error TEXT NOT NULL DEFAULT '',
                next_attempt_at INTEGER NOT NULL DEFAULT 0,
                dead_lettered_at INTEGER NOT NULL DEFAULT 0,
                dead_letter_reason TEXT NOT NULL DEFAULT ''
            );
        """)
        self.db.commit()

    def tearDown(self):
        self.db.close()

    def mark_synced_like_store(self, note_uuid: str, operation: str, updated_at: int, title: str, body: str) -> int:
        row = self.db.execute(
            "SELECT note_uuid FROM memory_sync_queue WHERE note_uuid=? AND operation=? AND updated_at=? AND title=? AND body=?",
            (note_uuid, operation, updated_at, title, body),
        ).fetchone()
        if row is None:
            return 0
        self.db.execute("DELETE FROM memory_sync_queue WHERE note_uuid=?", (note_uuid,))
        if operation == "upsert":
            self.db.execute(
                "UPDATE knowledge_notes SET synced_updated_at=? WHERE sync_uuid=? AND updated_at=? AND title=? AND body=? AND remote_device_id=''",
                (updated_at, note_uuid, updated_at, title, body),
            )
        return 1

    def delete_like_store(self, note_id: int, deleted_at: int) -> bool:
        db = self.db
        db.execute("BEGIN")
        try:
            metadata = db.execute(
                "SELECT remote_device_id, sync_uuid FROM knowledge_notes WHERE id = ? LIMIT 1",
                (note_id,),
            ).fetchone()
            if metadata is None:
                db.commit()
                return False
            deleted = db.execute(
                "DELETE FROM knowledge_notes WHERE id = ?", (note_id,)
            ).rowcount == 1
            if deleted and not metadata[0].strip() and metadata[1].strip():
                db.execute(
                    "INSERT OR REPLACE INTO memory_sync_queue(note_uuid, operation, updated_at) VALUES (?, 'delete', ?)",
                    (metadata[1], deleted_at),
                )
            db.commit()
            return deleted
        except Exception:
            db.rollback()
            raise

    def test_stale_acknowledgement_does_not_mark_newer_revision_as_synced(self):
        self.db.execute(
            "INSERT INTO knowledge_notes(id, title, body, remote_device_id, sync_uuid, updated_at) VALUES (15, 'Old', 'Old body', '', 'race-uuid', 700)"
        )
        self.db.execute(
            "INSERT INTO memory_sync_queue(note_uuid, operation, title, body, updated_at) VALUES ('race-uuid', 'upsert', 'New', 'New body', 701)"
        )
        self.db.commit()
        self.assertEqual(0, self.mark_synced_like_store('race-uuid', 'upsert', 700, 'Old', 'Old body'))
        self.db.commit()
        row = self.db.execute(
            "SELECT title, synced_updated_at FROM knowledge_notes WHERE sync_uuid='race-uuid'"
        ).fetchone()
        self.assertEqual(('Old', 0), row)
        self.assertEqual('New', self.db.execute(
            "SELECT title FROM memory_sync_queue WHERE note_uuid='race-uuid'"
        ).fetchone()[0])

    def test_local_delete_removes_row_and_enqueues_tombstone(self):
        self.db.execute("INSERT INTO knowledge_notes(id, remote_device_id, sync_uuid) VALUES (1, '', 'uuid-local')")
        self.db.commit()
        self.assertTrue(self.delete_like_store(1, 2000))
        self.assertEqual(0, self.db.execute("SELECT COUNT(*) FROM knowledge_notes").fetchone()[0])
        self.assertEqual(
            ('uuid-local', 'delete', 2000),
            self.db.execute("SELECT note_uuid, operation, updated_at FROM memory_sync_queue").fetchone(),
        )

    def test_remote_origin_delete_does_not_export_tombstone(self):
        self.db.execute("INSERT INTO knowledge_notes(id, remote_device_id, sync_uuid) VALUES (2, 'device-remote', 'uuid-remote')")
        self.db.commit()
        self.assertTrue(self.delete_like_store(2, 3000))
        self.assertEqual(0, self.db.execute("SELECT COUNT(*) FROM memory_sync_queue").fetchone()[0])

    def test_missing_note_does_not_enqueue_tombstone(self):
        self.assertFalse(self.delete_like_store(99, 3000))
        self.assertEqual(0, self.db.execute("SELECT COUNT(*) FROM memory_sync_queue").fetchone()[0])

    def test_queue_failure_rolls_back_local_delete(self):
        self.db.execute("INSERT INTO knowledge_notes(id, remote_device_id, sync_uuid) VALUES (3, '', 'uuid-fail')")
        self.db.commit()
        self.db.execute("CREATE TRIGGER reject_tombstone BEFORE INSERT ON memory_sync_queue BEGIN SELECT RAISE(ABORT, 'queue unavailable'); END")
        self.db.commit()
        with self.assertRaises(sqlite3.IntegrityError):
            self.delete_like_store(3, 4000)
        self.assertEqual(1, self.db.execute("SELECT COUNT(*) FROM knowledge_notes WHERE id=3").fetchone()[0])
        self.assertEqual(0, self.db.execute("SELECT COUNT(*) FROM memory_sync_queue").fetchone()[0])

    def backfill_like_store(self) -> int:
        return self.db.execute("""
            INSERT OR IGNORE INTO memory_sync_queue(
                note_uuid, operation, title, body, updated_at, attempts,
                last_error, next_attempt_at, dead_lettered_at, dead_letter_reason
            )
            SELECT note.sync_uuid, 'upsert', note.title, note.body, note.updated_at, 0, '', 0, 0, ''
            FROM knowledge_notes AS note
            WHERE note.remote_device_id = ''
              AND note.sync_uuid <> ''
              AND note.synced_updated_at < note.updated_at
              AND NOT EXISTS (
                  SELECT 1 FROM memory_sync_queue AS queued
                  WHERE queued.note_uuid = note.sync_uuid
              )
            ORDER BY note.updated_at ASC, note.id ASC
            LIMIT 50
        """).rowcount

    def test_successful_sync_does_not_backfill_the_same_revision_again(self):
        self.db.execute(
            "INSERT INTO knowledge_notes(id, title, body, remote_device_id, sync_uuid, updated_at) VALUES (14, 'Synced', 'Body', '', 'synced-uuid', 600)"
        )
        self.db.execute(
            "INSERT INTO memory_sync_queue(note_uuid, operation, title, body, updated_at) VALUES ('synced-uuid', 'upsert', 'Synced', 'Body', 600)"
        )
        self.db.commit()
        self.assertEqual(1, self.mark_synced_like_store('synced-uuid', 'upsert', 600, 'Synced', 'Body'))
        self.db.commit()
        self.assertEqual(600, self.db.execute("SELECT synced_updated_at FROM knowledge_notes WHERE id=14").fetchone()[0])
        self.assertEqual(0, self.backfill_like_store())

    def test_backfill_includes_legacy_local_and_excludes_remote(self):
        self.db.executemany(
            "INSERT INTO knowledge_notes(id, title, body, remote_device_id, sync_uuid, updated_at) VALUES (?, ?, ?, ?, ?, ?)",
            [
                (10, 'Legacy local', 'Legacy body', '', 'local-uuid', 100),
                (11, 'Remote note', 'Remote body', 'remote-device', 'remote-uuid', 101),
                (12, 'Missing id', 'No UUID', '', '', 102),
            ],
        )
        self.db.commit()
        self.assertEqual(1, self.backfill_like_store())
        row = self.db.execute("SELECT note_uuid, operation, title, body, updated_at FROM memory_sync_queue").fetchone()
        self.assertEqual(('local-uuid', 'upsert', 'Legacy local', 'Legacy body', 100), row)
        self.assertEqual(0, self.backfill_like_store())

    def test_backfill_never_resets_existing_quarantined_event(self):
        self.db.execute(
            "INSERT INTO knowledge_notes(id, remote_device_id, sync_uuid, updated_at) VALUES (13, '', 'quarantine-uuid', 500)"
        )
        self.db.execute(
            "INSERT INTO memory_sync_queue(note_uuid, operation, updated_at, attempts, last_error, next_attempt_at, dead_lettered_at, dead_letter_reason) "
            "VALUES ('quarantine-uuid', 'upsert', 500, 12, 'timeout', 1234, 1234, 'timeout')"
        )
        self.db.commit()
        self.assertEqual(0, self.backfill_like_store())
        row = self.db.execute(
            "SELECT attempts, last_error, next_attempt_at, dead_lettered_at, dead_letter_reason "
            "FROM memory_sync_queue WHERE note_uuid='quarantine-uuid'"
        ).fetchone()
        self.assertEqual((12, 'timeout', 1234, 1234, 'timeout'), row)


if __name__ == "__main__":
    unittest.main(verbosity=2)

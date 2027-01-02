#!/usr/bin/env python3
"""SQLite race-condition checks for Stage 28's conditional queue acknowledgements."""
import sqlite3
import unittest


class Stage28QueueAcknowledgementTests(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:")
        self.db.execute(
            """CREATE TABLE memory_sync_queue (
                note_uuid TEXT PRIMARY KEY NOT NULL,
                operation TEXT NOT NULL,
                title TEXT NOT NULL DEFAULT '',
                body TEXT NOT NULL DEFAULT '',
                updated_at INTEGER NOT NULL,
                attempts INTEGER NOT NULL DEFAULT 0,
                last_error TEXT NOT NULL DEFAULT '',
                next_attempt_at INTEGER NOT NULL DEFAULT 0,
                dead_lettered_at INTEGER NOT NULL DEFAULT 0,
                dead_letter_reason TEXT NOT NULL DEFAULT ''
            )"""
        )
        self.old_event = ("note-a", "upsert", "Old title", "Old body", 1000)
        self.new_event = ("note-a", "upsert", "New title", "New body", 2000)
        self.db.execute(
            "INSERT INTO memory_sync_queue(note_uuid, operation, title, body, updated_at) VALUES (?, ?, ?, ?, ?)",
            self.old_event,
        )

    def tearDown(self):
        self.db.close()

    @staticmethod
    def where(event):
        note_uuid, operation, title, body, updated_at = event
        return (
            "note_uuid = ? AND operation = ? AND updated_at = ? AND title = ? AND body = ?",
            (note_uuid, operation, str(updated_at), title, body),
        )

    def test_android_store_compares_all_snapshot_fields(self):
        from pathlib import Path
        source = (Path(__file__).resolve().parents[2] /
                  "android/app/src/main/java/com/automindai/knowledge/KnowledgeNoteStore.kt").read_text()
        self.assertIn(
            "note_uuid = ? AND operation = ? AND updated_at = ? AND title = ? AND body = ?",
            source,
        )

    def test_old_success_cannot_delete_newer_note_revision(self):
        self.db.execute(
            "INSERT OR REPLACE INTO memory_sync_queue(note_uuid, operation, title, body, updated_at) VALUES (?, ?, ?, ?, ?)",
            self.new_event,
        )
        where, args = self.where(self.old_event)
        changed = self.db.execute("DELETE FROM memory_sync_queue WHERE " + where, args).rowcount
        row = self.db.execute(
            "SELECT operation, title, body, updated_at FROM memory_sync_queue WHERE note_uuid = 'note-a'"
        ).fetchone()
        self.assertEqual(0, changed)
        self.assertEqual(("upsert", "New title", "New body", 2000), row)

    def test_old_failure_cannot_backoff_newer_note_revision(self):
        self.db.execute(
            "INSERT OR REPLACE INTO memory_sync_queue(note_uuid, operation, title, body, updated_at) VALUES (?, ?, ?, ?, ?)",
            self.new_event,
        )
        where, args = self.where(self.old_event)
        changed = self.db.execute(
            "UPDATE memory_sync_queue SET attempts = 1, last_error = 'old failure' WHERE " + where,
            args,
        ).rowcount
        row = self.db.execute(
            "SELECT attempts, last_error FROM memory_sync_queue WHERE note_uuid = 'note-a'"
        ).fetchone()
        self.assertEqual(0, changed)
        self.assertEqual((0, ""), row)

    def test_exact_event_can_be_acknowledged(self):
        where, args = self.where(self.old_event)
        changed = self.db.execute("DELETE FROM memory_sync_queue WHERE " + where, args).rowcount
        remaining = self.db.execute("SELECT COUNT(*) FROM memory_sync_queue").fetchone()[0]
        self.assertEqual(1, changed)
        self.assertEqual(0, remaining)

    def test_manual_retry_releases_only_exhausted_transient_events(self):
        self.db.execute(
            "UPDATE memory_sync_queue SET attempts = 12, last_error = 'timeout', "
            "dead_lettered_at = 1234, dead_letter_reason = 'timeout' WHERE note_uuid = 'note-a'"
        )
        changed = self.db.execute(
            "UPDATE memory_sync_queue SET attempts = 0, last_error = '', next_attempt_at = 0, "
            "dead_lettered_at = 0, dead_letter_reason = '' "
            "WHERE dead_lettered_at > 0 AND dead_letter_reason <> ?",
            ("Gateway rejected stale revision or note owner mismatch",),
        ).rowcount
        row = self.db.execute(
            "SELECT attempts, last_error, next_attempt_at, dead_lettered_at, dead_letter_reason "
            "FROM memory_sync_queue WHERE note_uuid = 'note-a'"
        ).fetchone()
        self.assertEqual(1, changed)
        self.assertEqual((0, "", 0, 0, ""), row)

    def test_manual_retry_preserves_terminal_gateway_rejection(self):
        self.db.execute(
            "UPDATE memory_sync_queue SET attempts = 1, last_error = 'owner mismatch', "
            "dead_lettered_at = 1234, dead_letter_reason = ? WHERE note_uuid = 'note-a'",
            ("Gateway rejected stale revision or note owner mismatch",),
        )
        changed = self.db.execute(
            "UPDATE memory_sync_queue SET attempts = 0, last_error = '', next_attempt_at = 0, "
            "dead_lettered_at = 0, dead_letter_reason = '' "
            "WHERE dead_lettered_at > 0 AND dead_letter_reason <> ?",
            ("Gateway rejected stale revision or note owner mismatch",),
        ).rowcount
        row = self.db.execute(
            "SELECT dead_lettered_at, dead_letter_reason FROM memory_sync_queue WHERE note_uuid = 'note-a'"
        ).fetchone()
        self.assertEqual(0, changed)
        self.assertEqual((1234, "Gateway rejected stale revision or note owner mismatch"), row)


class Stage28IntegrationSourceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from pathlib import Path
        cls.root = Path(__file__).resolve().parents[2]
        cls.activity = (cls.root / "android/app/src/main/java/com/automindai/knowledge/KnowledgeLibraryActivity.kt").read_text()
        cls.worker = (cls.root / "android/app/src/main/java/com/automindai/knowledge/MemorySyncWorker.kt").read_text()
        cls.policy = (cls.root / "android/app/src/main/java/com/automindai/knowledge/MemorySyncWorkPolicy.kt").read_text()
        cls.application = (cls.root / "android/app/src/main/java/com/automindai/DeviceFederationRuntime.kt").read_text()
        cls.main_activity = (cls.root / "android/app/src/main/java/com/automindai/MainActivity.kt").read_text()

    def test_activity_no_longer_owns_retry_or_network_loop(self):
        for obsolete in ("ScheduledThreadPoolExecutor", "ScheduledFuture", "flushMemorySyncQueue", "registerDefaultNetworkCallback"):
            self.assertNotIn(obsolete, self.activity)

    def test_worker_is_network_constrained_and_unique(self):
        self.assertIn("setRequiredNetworkType(NetworkType.CONNECTED)", self.worker)
        self.assertIn("enqueueUniqueWork(", self.worker)
        self.assertIn("enqueueUniquePeriodicWork(", self.worker)
        self.assertIn("ExistingWorkPolicy.APPEND_OR_REPLACE", self.worker)

    def test_disabling_consent_cancels_both_work_chains(self):
        self.assertIn("putBoolean(KEY_ENABLED, enabled)", self.worker)
        self.assertIn("cancelUniqueWork(ONE_TIME_WORK_NAME)", self.worker)
        self.assertIn("cancelUniqueWork(PERIODIC_WORK_NAME)", self.worker)

    def test_worker_rechecks_consent_and_uses_snapshot_transitions(self):
        self.assertGreaterEqual(self.worker.count("MemorySyncWorkScheduler.isEnabled(context)"), 2)
        self.assertIn("store.markSyncComplete(pending)", self.worker)
        self.assertIn("store.markSyncRejected(", self.worker)
        self.assertIn("store.markSyncFailed(", self.worker)

    def test_application_start_restarts_periodic_and_pending_work(self):
        # Startup scheduling is deferred to the application executor so
        # WorkManager/token access cannot delay the first rendered frame.
        self.assertIn("startupExecutor.execute {", self.application)
        self.assertIn(
            "MemorySyncWorkScheduler.onApplicationStart(this@AutoMindAIApplication)",
            self.application,
        )

    def test_saving_gateway_settings_triggers_immediate_delivery(self):
        self.assertIn("MemorySyncWorkScheduler.enqueueNow(applicationContext)", self.main_activity)
        self.assertIn('getSharedPreferences("knowledge_sync", MODE_PRIVATE).getBoolean("enabled", false)', self.main_activity)

    def test_worker_batch_and_periodic_interval_are_bounded(self):
        self.assertIn("MAX_BATCH_SIZE = 3", self.policy)
        self.assertIn("PERIODIC_INTERVAL_HOURS = 6L", self.policy)

    def test_quarantine_replay_is_explicit_and_excludes_terminal_rejections(self):
        store = (self.root / "android/app/src/main/java/com/automindai/knowledge/KnowledgeNoteStore.kt").read_text()
        self.assertIn("retryQuarantinedTransientEvents()", store)
        self.assertIn("dead_letter_reason <> ?", store)
        self.assertIn("KnowledgeNotePolicy.PERMANENT_GATEWAY_REJECTION", store)
        self.assertIn("retryQuarantinedSync()", self.activity)
        self.assertIn("retryableDeadLetteredSyncCount()", self.activity)
        self.assertIn("MemorySyncWorkScheduler.enqueueNow(applicationContext)", self.activity)
        self.assertIn("KnowledgeNotePolicy.PERMANENT_GATEWAY_REJECTION", self.worker)


if __name__ == "__main__":
    unittest.main(verbosity=2)

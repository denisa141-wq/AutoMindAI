package com.automindai.knowledge

import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import java.util.UUID

@RunWith(AndroidJUnit4::class)
class KnowledgeNoteDeleteTransactionTest {
    private val context by lazy { InstrumentationRegistry.getInstrumentation().targetContext }
    private lateinit var store: KnowledgeNoteStore

    @Before
    fun setUp() {
        context.deleteDatabase("automindai_knowledge.db")
        store = KnowledgeNoteStore(context)
    }

    @After
    fun tearDown() {
        store.close()
        context.deleteDatabase("automindai_knowledge.db")
    }

    @Test
    fun deletingLocalNoteAtomicallyQueuesTombstone() {
        store.save("Local note", "Local body")
        val note = store.search("Local note").single()

        assertTrue(store.delete(note.id))
        assertTrue(store.search("Local note").isEmpty())

        val pending = store.pendingSync().single()
        assertEquals(note.syncUuid, pending.noteUuid)
        assertEquals("delete", pending.operation)
    }

    @Test
    fun deletingRemoteOriginNoteDoesNotCreateOutboundTombstone() {
        val remoteId = UUID.randomUUID().toString()
        assertTrue(store.upsertRemote("remote-device", remoteId, "Remote note", "Remote body", System.currentTimeMillis()))
        val note = store.search("Remote note").single()

        assertTrue(store.delete(note.id))
        assertTrue(store.search("Remote note").isEmpty())
        assertTrue(store.pendingSync().isEmpty())
    }

    @Test
    fun queueFailureRollsBackLocalDelete() {
        store.save("Must remain", "Queue failure test")
        val note = store.search("Must remain").single()
        store.writableDatabase.execSQL(
            "CREATE TRIGGER reject_memory_tombstone BEFORE INSERT ON memory_sync_queue " +
                "BEGIN SELECT RAISE(ABORT, 'simulated queue failure'); END"
        )

        val failure = runCatching { store.delete(note.id) }.exceptionOrNull()
        assertTrue("Delete unexpectedly succeeded despite outbox failure", failure != null)
        assertEquals(1, store.search("Must remain").size)
        assertEquals("upsert", store.pendingSync().single().operation)
    }

    @Test
    fun backfillQueuesOnlyLegacyLocalNotesWithoutOverwritingExistingQueueState() {
        val legacyLocalId = UUID.randomUUID().toString()
        val remoteId = UUID.randomUUID().toString()
        store.writableDatabase.execSQL(
            "INSERT INTO knowledge_notes(title, body, updated_at, remote_device_id, remote_note_id, sync_uuid) " +
                "VALUES ('Legacy local', 'Legacy body', ?, '', '', ?)",
            arrayOf<Any>(System.currentTimeMillis(), legacyLocalId)
        )
        store.writableDatabase.execSQL(
            "INSERT INTO knowledge_notes(title, body, updated_at, remote_device_id, remote_note_id, sync_uuid) " +
                "VALUES ('Remote note', 'Body', ?, 'remote-device', ?, ?)",
            arrayOf<Any>(System.currentTimeMillis(), remoteId, remoteId)
        )

        assertEquals(1, store.enqueueMissingLocalNotesForSync())
        val queued = store.pendingSync().single()
        assertEquals(legacyLocalId, queued.noteUuid)
        assertEquals("upsert", queued.operation)
        assertEquals("Legacy local", queued.title)
        assertEquals("Legacy body", queued.body)
        assertEquals(0, store.enqueueMissingLocalNotesForSync())
    }

    @Test
    fun backfillDoesNotResetExistingTerminalRejection() {
        store.save("Already quarantined", "Keep this queue state")
        val event = store.pendingSync().single()
        store.markSyncRejected(event, KnowledgeNotePolicy.PERMANENT_GATEWAY_REJECTION)

        assertEquals(0, store.enqueueMissingLocalNotesForSync())
        assertEquals(1, store.deadLetteredSyncCount())
        assertTrue(store.pendingSync().isEmpty())
    }

    @Test
    fun successfulAcknowledgementPreventsLegacyBackfillFromRequeueingTheSameRevision() {
        store.save("Already delivered", "Acknowledgement test")
        val event = store.pendingSync().single()

        store.markSyncComplete(event)

        assertTrue(store.pendingSync().isEmpty())
        assertEquals(0, store.enqueueMissingLocalNotesForSync())
        val syncedAt = store.readableDatabase.rawQuery(
            "SELECT synced_updated_at FROM knowledge_notes WHERE sync_uuid = ?",
            arrayOf(event.noteUuid)
        ).use { cursor ->
            assertTrue(cursor.moveToFirst())
            cursor.getLong(0)
        }
        assertEquals(event.updatedAt, syncedAt)
    }

    @Test
    fun staleAcknowledgementCannotMarkANewerLocalRevisionAsSynced() {
        store.save("Old title", "Old body")
        val oldEvent = store.pendingSync().single()
        val newerTimestamp = oldEvent.updatedAt + 1L
        store.writableDatabase.execSQL(
            "UPDATE knowledge_notes SET title = ?, body = ?, updated_at = ? WHERE sync_uuid = ?",
            arrayOf<Any>("New title", "New body", newerTimestamp, oldEvent.noteUuid)
        )
        store.writableDatabase.execSQL(
            "UPDATE memory_sync_queue SET title = ?, body = ?, updated_at = ? WHERE note_uuid = ?",
            arrayOf<Any>("New title", "New body", newerTimestamp, oldEvent.noteUuid)
        )

        store.markSyncComplete(oldEvent)

        val pending = store.pendingSync().single()
        assertEquals("New title", pending.title)
        assertEquals(newerTimestamp, pending.updatedAt)
        val syncedAt = store.readableDatabase.rawQuery(
            "SELECT synced_updated_at FROM knowledge_notes WHERE sync_uuid = ?",
            arrayOf(oldEvent.noteUuid)
        ).use { cursor -> cursor.moveToFirst(); cursor.getLong(0) }
        assertEquals(0L, syncedAt)
    }

    @Test
    fun versionFourDatabaseAddsSyncMarkerWithoutChangingVersionOrLosingNotes() {
        store.close()
        val legacy = context.openOrCreateDatabase("automindai_knowledge.db", android.content.Context.MODE_PRIVATE, null)
        legacy.execSQL(
            "CREATE TABLE knowledge_notes (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, " +
                "body TEXT NOT NULL, updated_at INTEGER NOT NULL, remote_device_id TEXT NOT NULL DEFAULT '', " +
                "remote_note_id TEXT NOT NULL DEFAULT '', sync_uuid TEXT NOT NULL DEFAULT '')"
        )
        legacy.execSQL(
            "CREATE TABLE memory_sync_queue (note_uuid TEXT PRIMARY KEY NOT NULL, operation TEXT NOT NULL " +
                "CHECK(operation IN ('upsert','delete')), title TEXT NOT NULL DEFAULT '', body TEXT NOT NULL DEFAULT '', " +
                "updated_at INTEGER NOT NULL, attempts INTEGER NOT NULL DEFAULT 0, last_error TEXT NOT NULL DEFAULT '', " +
                "next_attempt_at INTEGER NOT NULL DEFAULT 0, dead_lettered_at INTEGER NOT NULL DEFAULT 0, " +
                "dead_letter_reason TEXT NOT NULL DEFAULT '')"
        )
        legacy.execSQL(
            "INSERT INTO knowledge_notes(title, body, updated_at, remote_device_id, remote_note_id, sync_uuid) " +
                "VALUES ('Preserved v4 note', 'Keep this data', 12345, '', '', 'legacy-v4-uuid')"
        )
        legacy.setVersion(4)
        legacy.close()

        store = KnowledgeNoteStore(context)
        val preserved = store.search("Preserved v4 note").single()
        assertEquals("Keep this data", preserved.body)
        val columns = store.readableDatabase.rawQuery("PRAGMA table_info(knowledge_notes)", null).use { cursor ->
            buildSet {
                while (cursor.moveToNext()) add(cursor.getString(1))
            }
        }
        assertTrue(columns.contains("synced_updated_at"))
        val syncedAt = store.readableDatabase.rawQuery(
            "SELECT synced_updated_at FROM knowledge_notes WHERE sync_uuid = 'legacy-v4-uuid'",
            null
        ).use { cursor -> cursor.moveToFirst(); cursor.getLong(0) }
        assertEquals(0L, syncedAt)
        assertEquals(4, store.readableDatabase.version)
    }
}

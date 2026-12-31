package com.automindai.knowledge

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper

internal data class KnowledgeNote(
    val id: Long,
    val title: String,
    val body: String,
    val updatedAt: Long,
    val originDeviceId: String = "",
    val originNoteId: String = "",
    val syncUuid: String = ""
)

internal data class PendingMemorySync(
    val noteUuid: String,
    val operation: String,
    val title: String,
    val body: String,
    val updatedAt: Long,
    val attempts: Int
)

internal object KnowledgeNotePolicy {
    const val MAX_TITLE_LENGTH = 120
    const val MAX_BODY_LENGTH = 20_000
    const val MAX_REMOTE_CLOCK_SKEW_MS = 5 * 60 * 1000L
    const val MAX_MEMORY_SYNC_ATTEMPTS = 12
    const val PERMANENT_GATEWAY_REJECTION = "Gateway rejected stale revision or note owner mismatch"

    fun memorySyncRetryDelayMillis(attempts: Int): Long {
        val exponent = attempts.coerceIn(1, 9)
        return minOf(300_000L, 1_000L shl exponent)
    }

    fun shouldDeadLetterMemorySync(attempts: Int): Boolean =
        attempts >= MAX_MEMORY_SYNC_ATTEMPTS

    fun isValidRemoteNoteId(value: String): Boolean =
        value.length in 1..128 && value.all { it.isLetterOrDigit() || it in "._-" }

    fun validateRemoteTimestamp(updatedAt: Long, nowMillis: Long = System.currentTimeMillis()): String? = when {
        updatedAt <= 0L -> "Invalid note timestamp"
        updatedAt > nowMillis + MAX_REMOTE_CLOCK_SKEW_MS -> "Remote note timestamp is too far in the future"
        else -> null
    }

    fun validate(title: String, body: String): String? = when {
        title.isBlank() -> "Укажите название заметки."
        title.length > MAX_TITLE_LENGTH -> "Название не должно превышать $MAX_TITLE_LENGTH символов."
        body.isBlank() -> "Добавьте текст заметки."
        body.length > MAX_BODY_LENGTH -> "Текст не должен превышать $MAX_BODY_LENGTH символов."
        else -> null
    }
}

/** App-private local notes. This is keyword search, not semantic/vector search. */
internal class KnowledgeNoteStore(context: Context) : SQLiteOpenHelper(
    context.applicationContext,
    DATABASE_NAME,
    null,
    DATABASE_VERSION
) {
    override fun onCreate(db: SQLiteDatabase) {
        db.execSQL(
            """CREATE TABLE $TABLE_NOTES (
                $COLUMN_ID INTEGER PRIMARY KEY AUTOINCREMENT,
                $COLUMN_TITLE TEXT NOT NULL,
                $COLUMN_BODY TEXT NOT NULL,
                $COLUMN_UPDATED_AT INTEGER NOT NULL,
                $COLUMN_REMOTE_DEVICE_ID TEXT NOT NULL DEFAULT '',
                $COLUMN_REMOTE_NOTE_ID TEXT NOT NULL DEFAULT '',
                $COLUMN_SYNC_UUID TEXT NOT NULL DEFAULT '',
                $COLUMN_SYNCED_UPDATED_AT INTEGER NOT NULL DEFAULT 0
            )""".trimIndent()
        )
        createIndexes(db)
        db.execSQL("CREATE UNIQUE INDEX IF NOT EXISTS notes_sync_uuid_idx ON $TABLE_NOTES($COLUMN_SYNC_UUID) WHERE $COLUMN_SYNC_UUID <> ''")
        createSyncBackfillIndex(db)
        createSyncQueue(db)
    }

    /**
     * Additive sync metadata is kept compatible with the v4 database version so a
     * Stage28 build can reopen the database after rollback and simply ignore the
     * extra column/index. The transaction also serializes concurrent helper opens.
     */
    override fun onOpen(db: SQLiteDatabase) {
        super.onOpen(db)
        if (db.isReadOnly) return
        db.beginTransaction()
        try {
            ensureNoteColumn(db, COLUMN_SYNCED_UPDATED_AT, "INTEGER NOT NULL DEFAULT 0")
            createSyncBackfillIndex(db)
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        if (oldVersion < 2) {
            db.execSQL("ALTER TABLE $TABLE_NOTES ADD COLUMN $COLUMN_REMOTE_DEVICE_ID TEXT NOT NULL DEFAULT ''")
            db.execSQL("ALTER TABLE $TABLE_NOTES ADD COLUMN $COLUMN_REMOTE_NOTE_ID TEXT NOT NULL DEFAULT ''")
            createIndexes(db)
        }
        if (oldVersion < 3) {
            db.execSQL("ALTER TABLE $TABLE_NOTES ADD COLUMN $COLUMN_SYNC_UUID TEXT NOT NULL DEFAULT ''")
            db.query(TABLE_NOTES, arrayOf(COLUMN_ID), "$COLUMN_SYNC_UUID = ''", null, null, null, null).use { cursor ->
                while (cursor.moveToNext()) {
                    val values = ContentValues().apply {
                        put(COLUMN_SYNC_UUID, java.util.UUID.randomUUID().toString())
                    }
                    db.update(TABLE_NOTES, values, "$COLUMN_ID = ?", arrayOf(cursor.getLong(0).toString()))
                }
            }
            db.execSQL("CREATE UNIQUE INDEX IF NOT EXISTS notes_sync_uuid_idx ON $TABLE_NOTES($COLUMN_SYNC_UUID) WHERE $COLUMN_SYNC_UUID <> ''")
        }
        ensureNoteColumn(db, COLUMN_SYNCED_UPDATED_AT, "INTEGER NOT NULL DEFAULT 0")
        createSyncBackfillIndex(db)
        createSyncQueue(db)
    }

    private fun createSyncBackfillIndex(db: SQLiteDatabase) {
        db.execSQL(
            "CREATE INDEX IF NOT EXISTS notes_sync_backfill_idx ON $TABLE_NOTES(" +
                "$COLUMN_REMOTE_DEVICE_ID, $COLUMN_SYNCED_UPDATED_AT, $COLUMN_UPDATED_AT, $COLUMN_ID) " +
                "WHERE $COLUMN_SYNC_UUID <> ''"
        )
    }

    private fun ensureNoteColumn(db: SQLiteDatabase, column: String, declaration: String) {
        val exists = db.rawQuery("PRAGMA table_info($TABLE_NOTES)", null).use { cursor ->
            var found = false
            while (cursor.moveToNext()) {
                if (cursor.getString(1) == column) {
                    found = true
                    break
                }
            }
            found
        }
        if (!exists) db.execSQL("ALTER TABLE $TABLE_NOTES ADD COLUMN $column $declaration")
    }

    private fun createSyncQueue(db: SQLiteDatabase) {
        db.execSQL("""CREATE TABLE IF NOT EXISTS memory_sync_queue (
            note_uuid TEXT PRIMARY KEY NOT NULL,
            operation TEXT NOT NULL CHECK(operation IN ('upsert','delete')),
            title TEXT NOT NULL DEFAULT '',
            body TEXT NOT NULL DEFAULT '',
            updated_at INTEGER NOT NULL,
            attempts INTEGER NOT NULL DEFAULT 0,
            last_error TEXT NOT NULL DEFAULT '',
            next_attempt_at INTEGER NOT NULL DEFAULT 0,
            dead_lettered_at INTEGER NOT NULL DEFAULT 0,
            dead_letter_reason TEXT NOT NULL DEFAULT ''
        )""".trimIndent())
        ensureSyncQueueColumn(db, "next_attempt_at", "INTEGER NOT NULL DEFAULT 0")
        ensureSyncQueueColumn(db, "dead_lettered_at", "INTEGER NOT NULL DEFAULT 0")
        ensureSyncQueueColumn(db, "dead_letter_reason", "TEXT NOT NULL DEFAULT ''")
        db.execSQL("CREATE INDEX IF NOT EXISTS memory_sync_queue_updated_idx ON memory_sync_queue(updated_at ASC)")
        db.execSQL("CREATE INDEX IF NOT EXISTS memory_sync_queue_retry_idx ON memory_sync_queue(dead_lettered_at, next_attempt_at, updated_at)")
    }

    private fun ensureSyncQueueColumn(db: SQLiteDatabase, column: String, declaration: String) {
        val exists = db.rawQuery("PRAGMA table_info(memory_sync_queue)", null).use { cursor ->
            var found = false
            while (cursor.moveToNext()) {
                if (cursor.getString(1) == column) {
                    found = true
                    break
                }
            }
            found
        }
        if (!exists) db.execSQL("ALTER TABLE memory_sync_queue ADD COLUMN $column $declaration")
    }

    private fun createIndexes(db: SQLiteDatabase) {
        db.execSQL("CREATE INDEX IF NOT EXISTS notes_updated_idx ON $TABLE_NOTES($COLUMN_UPDATED_AT DESC)")
        db.execSQL("CREATE UNIQUE INDEX IF NOT EXISTS notes_remote_origin_idx ON $TABLE_NOTES($COLUMN_REMOTE_DEVICE_ID, $COLUMN_REMOTE_NOTE_ID) WHERE $COLUMN_REMOTE_DEVICE_ID <> '' AND $COLUMN_REMOTE_NOTE_ID <> ''")
    }

    fun save(title: String, body: String): Long {
        val validationError = KnowledgeNotePolicy.validate(title, body)
        require(validationError == null) { validationError ?: "Invalid note" }
        val now = System.currentTimeMillis()
        val uuid = java.util.UUID.randomUUID().toString()
        val db = writableDatabase
        db.beginTransaction()
        return try {
            val values = ContentValues().apply {
                put(COLUMN_TITLE, title.trim())
                put(COLUMN_BODY, body.trim())
                put(COLUMN_UPDATED_AT, now)
                put(COLUMN_SYNC_UUID, uuid)
            }
            val id = db.insertOrThrow(TABLE_NOTES, null, values)
            enqueue(db, uuid, "upsert", title.trim(), body.trim(), now)
            db.setTransactionSuccessful()
            id
        } finally {
            db.endTransaction()
        }
    }

    private fun enqueue(
        db: SQLiteDatabase,
        uuid: String,
        operation: String,
        title: String,
        body: String,
        updatedAt: Long
    ) {
        val values = ContentValues().apply {
            put("note_uuid", uuid)
            put("operation", operation)
            put("title", title)
            put("body", body)
            put("updated_at", updatedAt)
            put("attempts", 0)
            put("last_error", "")
            put("next_attempt_at", 0L)
            put("dead_lettered_at", 0L)
            put("dead_letter_reason", "")
        }
        db.insertWithOnConflict("memory_sync_queue", null, values, SQLiteDatabase.CONFLICT_REPLACE)
    }

    fun pendingSync(limit: Int = 50, nowMillis: Long = System.currentTimeMillis()): List<PendingMemorySync> =
        readableDatabase.query(
            "memory_sync_queue",
            arrayOf("note_uuid", "operation", "title", "body", "updated_at", "attempts"),
            "dead_lettered_at = 0 AND next_attempt_at <= ?",
            arrayOf(nowMillis.toString()), null, null,
            "next_attempt_at ASC, updated_at ASC",
            limit.coerceIn(1, 200).toString()
        ).use { cursor ->
            buildList {
                while (cursor.moveToNext()) add(PendingMemorySync(
                    cursor.getString(0), cursor.getString(1), cursor.getString(2),
                    cursor.getString(3), cursor.getLong(4), cursor.getInt(5)
                ))
            }
        }

    /**
     * Backfill notes created by app versions that predate the durable sync queue.
     * Called only by the worker after the user has enabled synchronization. A note is
     * eligible only while its current revision has not been acknowledged. INSERT OR
     * IGNORE leaves retries, terminal rejections and existing queue state untouched.
     */
    fun enqueueMissingLocalNotesForSync(limit: Int = 50): Int {
        val boundedLimit = limit.coerceIn(1, 200)
        val db = writableDatabase
        db.beginTransaction()
        return try {
            val statement = db.compileStatement("""
                INSERT OR IGNORE INTO memory_sync_queue(
                    note_uuid, operation, title, body, updated_at, attempts,
                    last_error, next_attempt_at, dead_lettered_at, dead_letter_reason
                )
                SELECT note.$COLUMN_SYNC_UUID, 'upsert', note.$COLUMN_TITLE, note.$COLUMN_BODY,
                    note.$COLUMN_UPDATED_AT, 0, '', 0, 0, ''
                FROM $TABLE_NOTES AS note
                WHERE note.$COLUMN_REMOTE_DEVICE_ID = ''
                  AND note.$COLUMN_SYNC_UUID <> ''
                  AND note.$COLUMN_SYNCED_UPDATED_AT < note.$COLUMN_UPDATED_AT
                  AND NOT EXISTS (
                      SELECT 1 FROM memory_sync_queue AS queued
                      WHERE queued.note_uuid = note.$COLUMN_SYNC_UUID
                  )
                ORDER BY note.$COLUMN_UPDATED_AT ASC, note.$COLUMN_ID ASC
                LIMIT ?
            """.trimIndent())
            statement.bindLong(1, boundedLimit.toLong())
            val inserted = statement.executeUpdateDelete()
            db.setTransactionSuccessful()
            inserted
        } finally {
            db.endTransaction()
        }
    }

    fun nextSyncRetryAt(): Long? = readableDatabase.rawQuery(
        "SELECT MIN(next_attempt_at) FROM memory_sync_queue WHERE dead_lettered_at = 0",
        null
    ).use { cursor ->
        if (cursor.moveToFirst() && !cursor.isNull(0)) cursor.getLong(0) else null
    }

    fun deadLetteredSyncCount(): Int = readableDatabase.rawQuery(
        "SELECT COUNT(*) FROM memory_sync_queue WHERE dead_lettered_at > 0",
        null
    ).use { cursor -> if (cursor.moveToFirst()) cursor.getInt(0) else 0 }

    /** Count only exhausted retry events; terminal Gateway rejections are not safe to replay. */
    fun retryableDeadLetteredSyncCount(): Int = readableDatabase.rawQuery(
        "SELECT COUNT(*) FROM memory_sync_queue WHERE dead_lettered_at > 0 AND dead_letter_reason <> ?",
        arrayOf(KnowledgeNotePolicy.PERMANENT_GATEWAY_REJECTION)
    ).use { cursor -> if (cursor.moveToFirst()) cursor.getInt(0) else 0 }

    /** Release exhausted transient events for an explicit user-requested retry. */
    fun retryQuarantinedTransientEvents(): Int {
        val values = ContentValues().apply {
            put("attempts", 0)
            put("last_error", "")
            put("next_attempt_at", 0L)
            put("dead_lettered_at", 0L)
            put("dead_letter_reason", "")
        }
        return writableDatabase.update(
            "memory_sync_queue",
            values,
            "dead_lettered_at > 0 AND dead_letter_reason <> ?",
            arrayOf(KnowledgeNotePolicy.PERMANENT_GATEWAY_REJECTION)
        )
    }

    /** Resolve the current snapshot before acknowledging so sync metadata stays accurate. */
    fun markSyncComplete(uuid: String) {
        val event = readableDatabase.query(
            "memory_sync_queue",
            arrayOf("note_uuid", "operation", "title", "body", "updated_at", "attempts"),
            "note_uuid = ?",
            arrayOf(uuid),
            null, null, null, "1"
        ).use { cursor ->
            if (cursor.moveToFirst()) {
                PendingMemorySync(
                    cursor.getString(0), cursor.getString(1), cursor.getString(2),
                    cursor.getString(3), cursor.getLong(4), cursor.getInt(5)
                )
            } else null
        }
        if (event != null) markSyncComplete(event)
    }

    /**
     * Acknowledge only the exact snapshot sent; a newer edit must remain queued.
     * Successful upserts mark that exact local revision as synchronized so the
     * opt-in legacy backfill does not enqueue it again on every worker run.
     */
    fun markSyncComplete(event: PendingMemorySync) {
        val db = writableDatabase
        db.beginTransaction()
        try {
            val (selection, args) = eventSelection(event)
            val removed = db.delete("memory_sync_queue", selection, args)
            if (removed == 1 && event.operation == "upsert") {
                val values = ContentValues().apply {
                    put(COLUMN_SYNCED_UPDATED_AT, event.updatedAt)
                }
                db.update(
                    TABLE_NOTES,
                    values,
                    "$COLUMN_SYNC_UUID = ? AND $COLUMN_UPDATED_AT = ? AND $COLUMN_TITLE = ? AND $COLUMN_BODY = ? AND $COLUMN_REMOTE_DEVICE_ID = ''",
                    arrayOf(event.noteUuid, event.updatedAt.toString(), event.title, event.body)
                )
            }
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    fun markSyncFailed(uuid: String, error: String, nowMillis: Long = System.currentTimeMillis()) {
        recordSyncFailure(uuid, error, nowMillis, permanent = false, expectedEvent = null)
    }

    fun markSyncFailed(event: PendingMemorySync, error: String, nowMillis: Long = System.currentTimeMillis()) {
        recordSyncFailure(event.noteUuid, error, nowMillis, permanent = false, expectedEvent = event)
    }

    /** A server-side stale/owner rejection will not become valid by retrying. */
    fun markSyncRejected(uuid: String, error: String, nowMillis: Long = System.currentTimeMillis()) {
        recordSyncFailure(uuid, error, nowMillis, permanent = true, expectedEvent = null)
    }

    fun markSyncRejected(event: PendingMemorySync, error: String, nowMillis: Long = System.currentTimeMillis()) {
        recordSyncFailure(event.noteUuid, error, nowMillis, permanent = true, expectedEvent = event)
    }

    private fun eventSelection(event: PendingMemorySync): Pair<String, Array<String>> =
        "note_uuid = ? AND operation = ? AND updated_at = ? AND title = ? AND body = ?" to arrayOf(
            event.noteUuid, event.operation, event.updatedAt.toString(), event.title, event.body
        )

    private fun recordSyncFailure(
        uuid: String,
        error: String,
        nowMillis: Long,
        permanent: Boolean,
        expectedEvent: PendingMemorySync?
    ) {
        val db = writableDatabase
        db.beginTransaction()
        try {
            val (selection, args) = if (expectedEvent == null) {
                "note_uuid = ?" to arrayOf(uuid)
            } else {
                eventSelection(expectedEvent)
            }
            val attempts = db.query(
                "memory_sync_queue", arrayOf("attempts"), selection,
                args, null, null, null, "1"
            ).use { cursor -> if (cursor.moveToFirst()) cursor.getInt(0) else null } ?: return
            val nextAttempts = attempts + 1
            val deadLettered = permanent || KnowledgeNotePolicy.shouldDeadLetterMemorySync(nextAttempts)
            val cleanError = error.take(300)
            val values = ContentValues().apply {
                put("attempts", nextAttempts)
                put("last_error", cleanError)
                if (deadLettered) {
                    put("next_attempt_at", nowMillis)
                    put("dead_lettered_at", nowMillis.coerceAtLeast(1L))
                    put("dead_letter_reason", cleanError)
                } else {
                    put("next_attempt_at", nowMillis + KnowledgeNotePolicy.memorySyncRetryDelayMillis(nextAttempts))
                    put("dead_lettered_at", 0L)
                    put("dead_letter_reason", "")
                }
            }
            db.update("memory_sync_queue", values, selection, args)
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    /**
     * Delete a local note and enqueue its remote tombstone in one SQLite transaction.
     * Remote-origin notes are removed locally only; they must not be re-exported as
     * deletions owned by this device. A failed local delete never leaves a tombstone.
     */
    fun delete(id: Long, deletedAt: Long = System.currentTimeMillis()): Boolean {
        require(id > 0L) { "Invalid note id" }
        require(deletedAt > 0L) { "Invalid deletion timestamp" }
        val db = writableDatabase
        db.beginTransaction()
        return try {
            val metadata = db.query(
                TABLE_NOTES,
                arrayOf(COLUMN_REMOTE_DEVICE_ID, COLUMN_SYNC_UUID),
                "$COLUMN_ID = ?",
                arrayOf(id.toString()),
                null, null, null, "1"
            ).use { cursor ->
                if (cursor.moveToFirst()) cursor.getString(0).orEmpty() to cursor.getString(1).orEmpty()
                else null
            }
            val deleted = metadata != null &&
                db.delete(TABLE_NOTES, "$COLUMN_ID = ?", arrayOf(id.toString())) == 1
            if (deleted && metadata != null && metadata.first.isBlank() && metadata.second.isNotBlank()) {
                enqueue(db, metadata.second, "delete", "", "", deletedAt)
            }
            db.setTransactionSuccessful()
            deleted
        } finally {
            db.endTransaction()
        }
    }

    fun search(query: String): List<KnowledgeNote> {
        val normalized = query.trim()
        val selection = if (normalized.isEmpty()) null else
            "$COLUMN_TITLE LIKE ? OR $COLUMN_BODY LIKE ?"
        val pattern = "%$normalized%"
        val args = if (selection == null) null else arrayOf(pattern, pattern)
        return readableDatabase.query(
            TABLE_NOTES,
            arrayOf(COLUMN_ID, COLUMN_TITLE, COLUMN_BODY, COLUMN_UPDATED_AT, COLUMN_REMOTE_DEVICE_ID, COLUMN_REMOTE_NOTE_ID, COLUMN_SYNC_UUID),
            selection,
            args,
            null,
            null,
            "$COLUMN_UPDATED_AT DESC, $COLUMN_ID DESC"
        ).use { cursor ->
            buildList {
                while (cursor.moveToNext()) {
                    add(
                        KnowledgeNote(
                            id = cursor.getLong(0),
                            title = cursor.getString(1),
                            body = cursor.getString(2),
                            updatedAt = cursor.getLong(3),
                            originDeviceId = cursor.getString(4),
                            originNoteId = cursor.getString(5),
                            syncUuid = cursor.getString(6)
                        )
                    )
                }
            }
        }
    }

    fun upsertRemote(sourceDeviceId: String, remoteNoteId: String, title: String, body: String, updatedAt: Long): Boolean {
        require(com.automindai.DeviceEnvelope.isDeviceId(sourceDeviceId)) { "Invalid source device" }
        require(KnowledgeNotePolicy.isValidRemoteNoteId(remoteNoteId)) { "Invalid remote note ID" }
        val noteError = KnowledgeNotePolicy.validate(title, body)
        require(noteError == null) { noteError ?: "Invalid note" }
        val timestampError = KnowledgeNotePolicy.validateRemoteTimestamp(updatedAt)
        require(timestampError == null) { timestampError ?: "Invalid note timestamp" }
        val db = writableDatabase
        db.beginTransaction()
        return try {
            val existing = db.query(
                TABLE_NOTES, arrayOf(COLUMN_ID, COLUMN_UPDATED_AT),
                "$COLUMN_REMOTE_DEVICE_ID = ? AND $COLUMN_REMOTE_NOTE_ID = ?",
                arrayOf(sourceDeviceId, remoteNoteId), null, null, null
            ).use { cursor -> if (cursor.moveToFirst()) cursor.getLong(0) to cursor.getLong(1) else null }
            if (existing == null) {
                val values = ContentValues().apply {
                    put(COLUMN_TITLE, title.trim())
                    put(COLUMN_BODY, body.trim())
                    put(COLUMN_UPDATED_AT, updatedAt)
                    put(COLUMN_REMOTE_DEVICE_ID, sourceDeviceId)
                    put(COLUMN_REMOTE_NOTE_ID, remoteNoteId)
                    if (runCatching { java.util.UUID.fromString(remoteNoteId) }.isSuccess) {
                        put(COLUMN_SYNC_UUID, remoteNoteId)
                    }
                }
                db.insertOrThrow(TABLE_NOTES, null, values)
            } else if (updatedAt >= existing.second) {
                val values = ContentValues().apply {
                    put(COLUMN_TITLE, title.trim())
                    put(COLUMN_BODY, body.trim())
                    put(COLUMN_UPDATED_AT, updatedAt)
                }
                db.update(TABLE_NOTES, values, "$COLUMN_ID = ?", arrayOf(existing.first.toString()))
            }
            db.setTransactionSuccessful()
            true
        } finally {
            db.endTransaction()
        }
    }

    fun deleteRemote(sourceDeviceId: String, remoteNoteId: String): Boolean {
        require(com.automindai.DeviceEnvelope.isDeviceId(sourceDeviceId)) { "Invalid source device" }
        require(KnowledgeNotePolicy.isValidRemoteNoteId(remoteNoteId)) { "Invalid remote note ID" }
        return writableDatabase.delete(
            TABLE_NOTES,
            "$COLUMN_REMOTE_DEVICE_ID = ? AND $COLUMN_REMOTE_NOTE_ID = ?",
            arrayOf(sourceDeviceId, remoteNoteId)
        ) == 1
    }

    private companion object {
        const val DATABASE_NAME = "automindai_knowledge.db"
        const val DATABASE_VERSION = 4
        const val TABLE_NOTES = "knowledge_notes"
        const val COLUMN_ID = "id"
        const val COLUMN_TITLE = "title"
        const val COLUMN_BODY = "body"
        const val COLUMN_UPDATED_AT = "updated_at"
        const val COLUMN_REMOTE_DEVICE_ID = "remote_device_id"
        const val COLUMN_REMOTE_NOTE_ID = "remote_note_id"
        const val COLUMN_SYNC_UUID = "sync_uuid"
        const val COLUMN_SYNCED_UPDATED_AT = "synced_updated_at"
    }
}

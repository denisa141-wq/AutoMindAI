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
                $COLUMN_SYNC_UUID TEXT NOT NULL DEFAULT ''
            )""".trimIndent()
        )
        createIndexes(db)
        db.execSQL("CREATE UNIQUE INDEX IF NOT EXISTS notes_sync_uuid_idx ON $TABLE_NOTES($COLUMN_SYNC_UUID) WHERE $COLUMN_SYNC_UUID <> ''")
        createSyncQueue(db)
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
        createSyncQueue(db)
    }

    private fun createSyncQueue(db: SQLiteDatabase) {
        db.execSQL("""CREATE TABLE IF NOT EXISTS memory_sync_queue (
            note_uuid TEXT PRIMARY KEY NOT NULL,
            operation TEXT NOT NULL CHECK(operation IN ('upsert','delete')),
            title TEXT NOT NULL DEFAULT '',
            body TEXT NOT NULL DEFAULT '',
            updated_at INTEGER NOT NULL,
            attempts INTEGER NOT NULL DEFAULT 0,
            last_error TEXT NOT NULL DEFAULT ''
        )""".trimIndent())
        db.execSQL("CREATE INDEX IF NOT EXISTS memory_sync_queue_updated_idx ON memory_sync_queue(updated_at ASC)")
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

    private fun enqueue(db: SQLiteDatabase, uuid: String, operation: String,
                        title: String, body: String, updatedAt: Long) {
        val values = ContentValues().apply {
            put("note_uuid", uuid)
            put("operation", operation)
            put("title", title)
            put("body", body)
            put("updated_at", updatedAt)
            put("attempts", 0)
            put("last_error", "")
        }
        db.insertWithOnConflict("memory_sync_queue", null, values, SQLiteDatabase.CONFLICT_REPLACE)
    }

    fun pendingSync(limit: Int = 50): List<PendingMemorySync> =
        readableDatabase.query(
            "memory_sync_queue",
            arrayOf("note_uuid", "operation", "title", "body", "updated_at", "attempts"),
            null, null, null, null, "updated_at ASC", limit.coerceIn(1, 200).toString()
        ).use { cursor ->
            buildList {
                while (cursor.moveToNext()) add(PendingMemorySync(
                    cursor.getString(0), cursor.getString(1), cursor.getString(2),
                    cursor.getString(3), cursor.getLong(4), cursor.getInt(5)
                ))
            }
        }

    fun markSyncComplete(uuid: String) {
        writableDatabase.delete("memory_sync_queue", "note_uuid = ?", arrayOf(uuid))
    }

    fun markSyncFailed(uuid: String, error: String) {
        writableDatabase.execSQL(
            "UPDATE memory_sync_queue SET attempts = attempts + 1, last_error = ? WHERE note_uuid = ?",
            arrayOf(error.take(300), uuid)
        )
    }

    fun enqueueDelete(note: KnowledgeNote, deletedAt: Long = System.currentTimeMillis()) {
        if (note.syncUuid.isBlank()) return
        val db = writableDatabase
        db.beginTransaction()
        try {
            enqueue(db, note.syncUuid, "delete", "", "", deletedAt)
            db.setTransactionSuccessful()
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

    fun delete(id: Long): Boolean =
        writableDatabase.delete(TABLE_NOTES, "$COLUMN_ID = ?", arrayOf(id.toString())) == 1

    private companion object {
        const val DATABASE_NAME = "automindai_knowledge.db"
        const val DATABASE_VERSION = 3
        const val TABLE_NOTES = "knowledge_notes"
        const val COLUMN_ID = "id"
        const val COLUMN_TITLE = "title"
        const val COLUMN_BODY = "body"
        const val COLUMN_UPDATED_AT = "updated_at"
        const val COLUMN_REMOTE_DEVICE_ID = "remote_device_id"
        const val COLUMN_REMOTE_NOTE_ID = "remote_note_id"
        const val COLUMN_SYNC_UUID = "sync_uuid"
    }
}

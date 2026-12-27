package com.automindai.knowledge

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper

internal data class KnowledgeNote(
    val id: Long,
    val title: String,
    val body: String,
    val updatedAt: Long
)

internal object KnowledgeNotePolicy {
    const val MAX_TITLE_LENGTH = 120
    const val MAX_BODY_LENGTH = 20_000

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
                $COLUMN_UPDATED_AT INTEGER NOT NULL
            )""".trimIndent()
        )
        db.execSQL("CREATE INDEX notes_updated_idx ON $TABLE_NOTES($COLUMN_UPDATED_AT DESC)")
    }

    override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        // Preserve user notes. Future schema changes must use explicit migrations.
    }

    fun save(title: String, body: String): Long {
        val validationError = KnowledgeNotePolicy.validate(title, body)
        require(validationError == null) { validationError ?: "Invalid note" }
        val values = ContentValues().apply {
            put(COLUMN_TITLE, title.trim())
            put(COLUMN_BODY, body.trim())
            put(COLUMN_UPDATED_AT, System.currentTimeMillis())
        }
        return writableDatabase.insertOrThrow(TABLE_NOTES, null, values)
    }

    fun search(query: String): List<KnowledgeNote> {
        val normalized = query.trim()
        val selection = if (normalized.isEmpty()) null else
            "$COLUMN_TITLE LIKE ? OR $COLUMN_BODY LIKE ?"
        val pattern = "%$normalized%"
        val args = if (selection == null) null else arrayOf(pattern, pattern)
        return readableDatabase.query(
            TABLE_NOTES,
            arrayOf(COLUMN_ID, COLUMN_TITLE, COLUMN_BODY, COLUMN_UPDATED_AT),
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
                            updatedAt = cursor.getLong(3)
                        )
                    )
                }
            }
        }
    }

    fun delete(id: Long): Boolean =
        writableDatabase.delete(TABLE_NOTES, "$COLUMN_ID = ?", arrayOf(id.toString())) == 1

    private companion object {
        const val DATABASE_NAME = "automindai_knowledge.db"
        const val DATABASE_VERSION = 1
        const val TABLE_NOTES = "knowledge_notes"
        const val COLUMN_ID = "id"
        const val COLUMN_TITLE = "title"
        const val COLUMN_BODY = "body"
        const val COLUMN_UPDATED_AT = "updated_at"
    }
}

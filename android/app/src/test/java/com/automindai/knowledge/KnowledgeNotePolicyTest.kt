package com.automindai.knowledge

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class KnowledgeNotePolicyTest {
    @Test
    fun rejectsBlankTitleAndBody() {
        assertEquals("Укажите название заметки.", KnowledgeNotePolicy.validate("  ", "text"))
        assertEquals("Добавьте текст заметки.", KnowledgeNotePolicy.validate("title", "  "))
    }

    @Test
    fun acceptsValidNote() {
        assertNull(KnowledgeNotePolicy.validate("Диагностика", "Ошибка P0301"))
    }

    @Test
    fun enforcesTitleAndBodyLimits() {
        assertEquals(
            "Название не должно превышать ${KnowledgeNotePolicy.MAX_TITLE_LENGTH} символов.",
            KnowledgeNotePolicy.validate("x".repeat(KnowledgeNotePolicy.MAX_TITLE_LENGTH + 1), "body")
        )
        assertEquals(
            "Текст не должен превышать ${KnowledgeNotePolicy.MAX_BODY_LENGTH} символов.",
            KnowledgeNotePolicy.validate("title", "x".repeat(KnowledgeNotePolicy.MAX_BODY_LENGTH + 1))
        )
    }

    @Test
    fun acceptsExactLengthLimits() {
        assertNull(
            KnowledgeNotePolicy.validate(
                "t".repeat(KnowledgeNotePolicy.MAX_TITLE_LENGTH),
                "b".repeat(KnowledgeNotePolicy.MAX_BODY_LENGTH)
            )
        )
    }
    @Test
    fun rejectsInvalidRemoteTimestamps() {
        assertEquals("Invalid note timestamp", KnowledgeNotePolicy.validateRemoteTimestamp(0L, 1_000_000L))
        assertEquals("Invalid note timestamp", KnowledgeNotePolicy.validateRemoteTimestamp(-1L, 1_000_000L))
    }

    @Test
    fun rejectsRemoteTimestampTooFarInFuture() {
        val now = 1_000_000L
        assertEquals(
            "Remote note timestamp is too far in the future",
            KnowledgeNotePolicy.validateRemoteTimestamp(now + KnowledgeNotePolicy.MAX_REMOTE_CLOCK_SKEW_MS + 1L, now)
        )
    }

    @Test
    fun acceptsRemoteTimestampWithinAllowedClockSkew() {
        val now = 1_000_000L
        assertNull(KnowledgeNotePolicy.validateRemoteTimestamp(now - 60_000L, now))
        assertNull(KnowledgeNotePolicy.validateRemoteTimestamp(now + KnowledgeNotePolicy.MAX_REMOTE_CLOCK_SKEW_MS, now))
    }

    @Test
    fun validatesRemoteNoteIds() {
        assertEquals(true, KnowledgeNotePolicy.isValidRemoteNoteId("12345"))
        assertEquals(true, KnowledgeNotePolicy.isValidRemoteNoteId("note.alpha-1"))
        assertEquals(false, KnowledgeNotePolicy.isValidRemoteNoteId(""))
        assertEquals(false, KnowledgeNotePolicy.isValidRemoteNoteId("../other"))
        assertEquals(false, KnowledgeNotePolicy.isValidRemoteNoteId("x".repeat(129)))
    }

}

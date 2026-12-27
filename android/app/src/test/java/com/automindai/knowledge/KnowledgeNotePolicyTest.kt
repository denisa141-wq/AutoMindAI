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
}

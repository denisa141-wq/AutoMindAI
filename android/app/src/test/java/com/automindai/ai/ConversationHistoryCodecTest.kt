package com.automindai.ai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.json.JSONArray
import org.json.JSONObject

class ConversationHistoryCodecTest {
    @Test
    fun roundTripsRecentConversationTurns() {
        val history = listOf(
            ConversationTurn("Первый вопрос", "Первый ответ"),
            ConversationTurn("Второй вопрос", "Второй ответ")
        )

        assertEquals(history, ConversationHistoryCodec.decode(ConversationHistoryCodec.encode(history)))
    }

    @Test
    fun encodeKeepsOnlyTheMostRecentTurns() {
        val history = (1..5).map { ConversationTurn("user-$it", "assistant-$it") }

        assertEquals(
            listOf(
                ConversationTurn("user-4", "assistant-4"),
                ConversationTurn("user-5", "assistant-5")
            ),
            ConversationHistoryCodec.decode(ConversationHistoryCodec.encode(history))
        )
    }

    @Test
    fun decodeRejectsMalformedOrOversizedPayloads() {
        assertTrue(ConversationHistoryCodec.decode("not-json").isEmpty())
        assertTrue(ConversationHistoryCodec.decode("x".repeat(32_769)).isEmpty())
    }

    @Test
    fun decodeSkipsBlankEntriesAndBoundsStoredText() {
        val payload = JSONArray()
            .put(JSONObject().put("user", "").put("assistant", "ignored"))
            .put(JSONObject().put("user", "question").put("assistant", "answer"))
            .toString()

        assertEquals(
            listOf(ConversationTurn("question", "answer")),
            ConversationHistoryCodec.decode(payload)
        )
    }
}

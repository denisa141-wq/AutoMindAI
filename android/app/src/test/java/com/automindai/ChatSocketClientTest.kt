package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Test

class ChatSocketClientTest {
    @Test
    fun malformedEndpointReportsErrorInsteadOfThrowing() {
        var reportedState: String? = null
        var reportedError: String? = null
        val client = ChatSocketClient(
            onState = { reportedState = it },
            onText = {},
            onError = { reportedError = it }
        )

        client.connect("wss://")

        assertEquals("Некорректный адрес", reportedState)
        assertNotNull(reportedError)
        assertEquals(
            "Некорректный WebSocket-адрес. Проверьте адрес сервера.",
            reportedError
        )
        client.disconnect()
    }
}

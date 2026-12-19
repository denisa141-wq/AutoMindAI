package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Test

class ChatSocketClientTest {
    @Test
    fun rejectsNonTlsEndpointAtTransportBoundary() {
        var reportedState: String? = null
        var reportedError: String? = null
        val client = ChatSocketClient(
            onState = { reportedState = it },
            onText = {},
            onError = { reportedError = it }
        )

        client.connect("http://example.invalid/ws")

        assertEquals("Небезопасный адрес", reportedState)
        assertEquals("Разрешены только защищённые WebSocket-адреса wss://.", reportedError)
        client.disconnect()
    }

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

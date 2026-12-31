package com.automindai.speech

import org.junit.Assert.*
import org.junit.Test

class SpeechEngineGatewayTest {
    @Test fun requiresHttpsEndpoint() {
        assertNull(SpeechEngineGateway.validateBaseUrl("https://speech.local"))
        assertNotNull(SpeechEngineGateway.validateBaseUrl("http://speech.local"))
        assertNotNull(SpeechEngineGateway.validateBaseUrl("https://user:pass@speech.local"))
        assertNotNull(SpeechEngineGateway.validateBaseUrl("https://speech.local/path?q=x"))
    }

    @Test fun wrapsPcm16AsMono16KhzWav() {
        val pcm = byteArrayOf(1, 0, 2, 0)
        val wav = SpeechEngineGateway.pcm16ToWav(pcm)
        assertEquals(48, wav.size)
        assertEquals("RIFF", String(wav, 0, 4, Charsets.US_ASCII))
        assertEquals("WAVE", String(wav, 8, 4, Charsets.US_ASCII))
        assertEquals(16_000, littleEndianInt(wav, 24))
        assertEquals(32_000, littleEndianInt(wav, 28))
        assertEquals(4, littleEndianInt(wav, 40))
        assertArrayEquals(pcm, wav.copyOfRange(44, 48))
    }

    @Test fun rejectsOddPcmLength() {
        try {
            SpeechEngineGateway.pcm16ToWav(byteArrayOf(1))
            fail("Odd PCM byte count must be rejected")
        } catch (_: IllegalArgumentException) { }
    }

    private fun littleEndianInt(bytes: ByteArray, offset: Int): Int =
        (bytes[offset].toInt() and 0xff) or
            ((bytes[offset + 1].toInt() and 0xff) shl 8) or
            ((bytes[offset + 2].toInt() and 0xff) shl 16) or
            ((bytes[offset + 3].toInt() and 0xff) shl 24)
}

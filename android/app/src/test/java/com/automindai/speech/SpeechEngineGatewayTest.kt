package com.automindai.speech

import okhttp3.OkHttpClient
import org.junit.Assert.*
import org.junit.Test
import java.io.IOException
import java.util.concurrent.CountDownLatch
import java.util.concurrent.ExecutionException
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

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


    @Test fun cancelCurrentRequestCancelsInFlightSynthesis() {
        val entered = CountDownLatch(1)
        val observedCancellation = AtomicBoolean(false)
        val client = OkHttpClient.Builder()
            .addInterceptor { chain ->
                entered.countDown()
                val deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(3)
                while (!chain.call().isCanceled() && System.nanoTime() < deadline) {
                    Thread.sleep(5)
                }
                observedCancellation.set(chain.call().isCanceled())
                throw IOException("Cancelled by test")
            }
            .build()
        val gateway = SpeechEngineGateway("https://speech.local", "test-token", client)
        val executor = Executors.newSingleThreadExecutor()
        try {
            val pending = executor.submit { gateway.synthesize("Проверка отмены") }
            assertTrue("Synthesis request did not start", entered.await(2, TimeUnit.SECONDS))
            gateway.cancelCurrentRequest()
            try {
                pending.get(2, TimeUnit.SECONDS)
                fail("Cancelled synthesis must not return audio")
            } catch (error: ExecutionException) {
                assertTrue(error.cause is IOException)
            }
            assertTrue("The in-flight OkHttp call should observe cancellation", observedCancellation.get())
        } finally {
            gateway.close()
            executor.shutdownNow()
        }
    }


    @Test fun cancelBeforeSynthesisPreventsLateCallRegistration() {
        val interceptorInvoked = AtomicBoolean(false)
        val client = OkHttpClient.Builder()
            .addInterceptor { _ ->
                interceptorInvoked.set(true)
                throw IOException("The cancelled gateway must not reach the interceptor")
            }
            .build()
        val gateway = SpeechEngineGateway("https://speech.local", "test-token", client)
        try {
            gateway.cancelCurrentRequest()
            try {
                gateway.synthesize("Не запускать")
                fail("A cancelled gateway must reject later synthesis")
            } catch (_: IOException) {
                // Expected: cancellation can happen between gateway creation
                // and registration of the OkHttp call.
            }
            assertFalse("Cancelled request must not reach the network interceptor", interceptorInvoked.get())
        } finally {
            gateway.close()
        }
    }

    private fun littleEndianInt(bytes: ByteArray, offset: Int): Int =
        (bytes[offset].toInt() and 0xff) or
            ((bytes[offset + 1].toInt() and 0xff) shl 8) or
            ((bytes[offset + 2].toInt() and 0xff) shl 16) or
            ((bytes[offset + 3].toInt() and 0xff) shl 24)
}

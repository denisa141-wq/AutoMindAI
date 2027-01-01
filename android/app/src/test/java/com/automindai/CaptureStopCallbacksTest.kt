package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Test

class CaptureStopCallbacksTest {
    @Test
    fun callbacksRunOnlyWhenCaptureCompletesAndOnlyOnce() {
        val callbacks = CaptureStopCallbacks()
        var completed = 0

        callbacks.add { completed += 1 }
        callbacks.add { completed += 10 }

        assertEquals(0, completed)
        callbacks.drain()
        assertEquals(11, completed)

        callbacks.drain()
        assertEquals(11, completed)
    }

    @Test
    fun callbackFailureDoesNotPreventOtherStopAcknowledgements() {
        val callbacks = CaptureStopCallbacks()
        var completed = false

        callbacks.add { error("simulated callback failure") }
        callbacks.add { completed = true }

        callbacks.drain()

        assertEquals(true, completed)
    }
}

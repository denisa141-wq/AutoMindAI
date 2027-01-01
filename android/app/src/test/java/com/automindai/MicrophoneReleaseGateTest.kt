package com.automindai

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class MicrophoneReleaseGateTest {
    @Test
    fun blocksAllFutureAcquisitionsAfterUnconfirmedRelease() {
        val gate = MicrophoneReleaseGate()

        assertFalse(gate.isBlocked())
        gate.beginRelease()
        assertTrue(gate.isBlocked())

        // A newly created Activity remains blocked until release is confirmed.
        gate.confirmRelease()
        assertFalse(gate.isBlocked())

        gate.beginRelease()
        gate.block()
        gate.confirmRelease()
        assertTrue(gate.isBlocked())

        // Repeated failure signals cannot reopen the process gate.
        gate.block()
        assertTrue(gate.isBlocked())
    }
}

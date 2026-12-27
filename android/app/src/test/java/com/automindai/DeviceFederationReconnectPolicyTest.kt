package com.automindai

import org.junit.Assert.assertEquals
import org.junit.Test

class DeviceFederationReconnectPolicyTest {
    @Test
    fun delayUsesBoundedExponentialBackoff() {
        assertEquals(1_000L, DeviceFederationReconnectPolicy.delayMillis(0))
        assertEquals(2_000L, DeviceFederationReconnectPolicy.delayMillis(1))
        assertEquals(4_000L, DeviceFederationReconnectPolicy.delayMillis(2))
        assertEquals(8_000L, DeviceFederationReconnectPolicy.delayMillis(3))
        assertEquals(16_000L, DeviceFederationReconnectPolicy.delayMillis(4))
        assertEquals(30_000L, DeviceFederationReconnectPolicy.delayMillis(5))
        assertEquals(30_000L, DeviceFederationReconnectPolicy.delayMillis(20))
    }

    @Test
    fun negativeAttemptCannotProduceInvalidDelay() {
        assertEquals(1_000L, DeviceFederationReconnectPolicy.delayMillis(-1))
    }
}

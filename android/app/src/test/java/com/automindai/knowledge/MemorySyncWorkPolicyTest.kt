package com.automindai.knowledge

import org.junit.Assert.assertEquals
import org.junit.Test

class MemorySyncWorkPolicyTest {
    @Test
    fun workerBatchStaysWithinBoundedExecutionWindow() {
        assertEquals(3, MemorySyncWorkPolicy.MAX_BATCH_SIZE)
        assertEquals(6L, MemorySyncWorkPolicy.PERIODIC_INTERVAL_HOURS)
    }

    @Test
    fun alreadyDueQueueIsDeferredByMinimumOneSecond() {
        assertEquals(1_000L, MemorySyncWorkPolicy.nextRunDelayMillis(9_000L, 10_000L))
        assertEquals(1_000L, MemorySyncWorkPolicy.nextRunDelayMillis(10_000L, 10_000L))
    }

    @Test
    fun futureRetryTimeIsPreserved() {
        assertEquals(15_000L, MemorySyncWorkPolicy.nextRunDelayMillis(25_000L, 10_000L))
    }
}

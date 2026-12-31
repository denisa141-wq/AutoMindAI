package com.automindai.knowledge

/** Pure scheduling limits shared by the WorkManager dispatcher and unit tests. */
internal object MemorySyncWorkPolicy {
    const val MAX_BATCH_SIZE = 3
    const val PERIODIC_INTERVAL_HOURS = 6L
    const val MIN_RETRY_DELAY_MILLIS = 1_000L

    fun nextRunDelayMillis(nextAttemptAt: Long, nowMillis: Long): Long =
        if (nextAttemptAt <= nowMillis) MIN_RETRY_DELAY_MILLIS
        else (nextAttemptAt - nowMillis).coerceAtLeast(MIN_RETRY_DELAY_MILLIS)
}

package com.automindai.knowledge

import androidx.core.content.edit
import android.content.Context
import android.util.Log
import androidx.work.BackoffPolicy
import androidx.work.Constraints
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkManager
import androidx.work.Worker
import androidx.work.WorkerParameters
import com.automindai.AndroidDeviceIdentity
import com.automindai.ai.EncryptedAiSettings
import java.util.concurrent.TimeUnit

/** Owns durable OS-managed scheduling; note content and consent stay in the app's local stores. */
internal object MemorySyncWorkScheduler {
    private const val PREFERENCES = "knowledge_sync"
    private const val KEY_ENABLED = "enabled"
    private const val ONE_TIME_WORK_NAME = "automindai-memory-sync-now"
    private const val PERIODIC_WORK_NAME = "automindai-memory-sync-periodic"

    fun onApplicationStart(context: Context) {
        val appContext = context.applicationContext
        // Synchronization is opt-in. Avoid initializing WorkManager on every cold
        // launch when the user has not enabled memory synchronization. Disabling
        // explicitly still cancels both unique jobs in setEnabled(false).
        if (!isEnabled(appContext)) return
        ensurePeriodic(appContext)
        enqueueNow(appContext)
    }

    fun setEnabled(context: Context, enabled: Boolean) {
        val appContext = context.applicationContext
        appContext.getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE)
            .edit { putBoolean(KEY_ENABLED, enabled) }
        val manager = WorkManager.getInstance(appContext)
        if (enabled) {
            ensurePeriodic(appContext)
            enqueueNow(appContext)
        } else {
            manager.cancelUniqueWork(ONE_TIME_WORK_NAME)
            manager.cancelUniqueWork(PERIODIC_WORK_NAME)
        }
    }

    fun isEnabled(context: Context): Boolean = context.applicationContext
        .getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE)
        .getBoolean(KEY_ENABLED, false)

    fun enqueueNow(context: Context) {
        val appContext = context.applicationContext
        if (!isEnabled(appContext)) return
        ensurePeriodic(appContext)
        val request = OneTimeWorkRequestBuilder<MemorySyncWorker>()
            .setConstraints(networkConstraints())
            .setBackoffCriteria(BackoffPolicy.EXPONENTIAL, 30, TimeUnit.SECONDS)
            .build()
        WorkManager.getInstance(appContext).enqueueUniqueWork(
            ONE_TIME_WORK_NAME,
            ExistingWorkPolicy.REPLACE,
            request
        )
    }

    /** Append new local note work without cancelling an upload that is already in flight. */
    fun enqueuePending(context: Context) {
        val appContext = context.applicationContext
        if (!isEnabled(appContext)) return
        ensurePeriodic(appContext)
        val request = OneTimeWorkRequestBuilder<MemorySyncWorker>()
            .setConstraints(networkConstraints())
            .setBackoffCriteria(BackoffPolicy.EXPONENTIAL, 30, TimeUnit.SECONDS)
            .build()
        WorkManager.getInstance(appContext).enqueueUniqueWork(
            ONE_TIME_WORK_NAME,
            ExistingWorkPolicy.APPEND_OR_REPLACE,
            request
        )
    }

    internal fun enqueueRetry(context: Context, delayMillis: Long) {
        val appContext = context.applicationContext
        if (!isEnabled(appContext)) return
        val request = OneTimeWorkRequestBuilder<MemorySyncWorker>()
            .setConstraints(networkConstraints())
            .setInitialDelay(delayMillis.coerceAtLeast(MemorySyncWorkPolicy.MIN_RETRY_DELAY_MILLIS), TimeUnit.MILLISECONDS)
            .setBackoffCriteria(BackoffPolicy.EXPONENTIAL, 30, TimeUnit.SECONDS)
            .build()
        WorkManager.getInstance(appContext).enqueueUniqueWork(
            ONE_TIME_WORK_NAME,
            ExistingWorkPolicy.APPEND_OR_REPLACE,
            request
        )
    }

    internal fun enqueueIfIdle(context: Context) {
        val appContext = context.applicationContext
        if (!isEnabled(appContext)) return
        val request = OneTimeWorkRequestBuilder<MemorySyncWorker>()
            .setConstraints(networkConstraints())
            .setBackoffCriteria(BackoffPolicy.EXPONENTIAL, 30, TimeUnit.SECONDS)
            .build()
        WorkManager.getInstance(appContext).enqueueUniqueWork(
            ONE_TIME_WORK_NAME,
            ExistingWorkPolicy.KEEP,
            request
        )
    }

    private fun ensurePeriodic(context: Context) {
        val request = PeriodicWorkRequestBuilder<MemorySyncScheduleWorker>(
            MemorySyncWorkPolicy.PERIODIC_INTERVAL_HOURS,
            TimeUnit.HOURS
        )
            .setConstraints(networkConstraints())
            .build()
        WorkManager.getInstance(context).enqueueUniquePeriodicWork(
            PERIODIC_WORK_NAME,
            ExistingPeriodicWorkPolicy.KEEP,
            request
        )
    }

    private fun networkConstraints() = Constraints.Builder()
        .setRequiredNetworkType(NetworkType.CONNECTED)
        .build()
}

/** Periodic trigger only; the unique one-time chain performs the actual queue delivery. */
class MemorySyncScheduleWorker(context: Context, params: WorkerParameters) : Worker(context, params) {
    override fun doWork(): Result {
        if (MemorySyncWorkScheduler.isEnabled(applicationContext)) {
            MemorySyncWorkScheduler.enqueueIfIdle(applicationContext)
        }
        return Result.success()
    }
}

/** Persistent, network-constrained delivery of the existing SQLite outbox. */
class MemorySyncWorker(context: Context, params: WorkerParameters) : Worker(context, params) {
    @Volatile
    private var activeGateway: RemoteSemanticMemoryGateway? = null

    override fun doWork(): Result {
        val context = applicationContext
        if (!MemorySyncWorkScheduler.isEnabled(context)) return Result.success()
        val store = KnowledgeNoteStore(context)
        try {
            if (!MemorySyncWorkScheduler.isEnabled(context)) return Result.success()
            val backfilled = store.enqueueMissingLocalNotesForSync()
            if (backfilled > 0) Log.i(TAG, "Queued $backfilled legacy local note(s) for opt-in synchronization")
            val pendingEvents = store.pendingSync(MemorySyncWorkPolicy.MAX_BATCH_SIZE)
            if (pendingEvents.isNotEmpty()) {
                val settings = EncryptedAiSettings(context)
                val endpoint = settings.readMemoryGatewayUrl()
                val token = runCatching { settings.readMemoryGatewayToken() }.getOrDefault("")
                if (RemoteSemanticMemoryGateway.validateBaseUrl(endpoint) != null || token.isBlank()) {
                    Log.i(TAG, "Memory sync is enabled but Gateway credentials are not configured")
                    return Result.success()
                }

                val deviceId = AndroidDeviceIdentity(context).getOrCreate()
                val gateway = RemoteSemanticMemoryGateway(endpoint, token)
                activeGateway = gateway
                try {
                    gateway.use { client ->
                        for (pending in pendingEvents) {
                            if (isStopped || !MemorySyncWorkScheduler.isEnabled(context)) break
                            try {
                                val accepted = when (pending.operation) {
                                    "upsert" -> client.upsert(
                                        pending.noteUuid, deviceId, pending.title, pending.body, pending.updatedAt
                                    )
                                    "delete" -> client.delete(pending.noteUuid, deviceId, pending.updatedAt)
                                    else -> false
                                }
                                if (accepted) {
                                    store.markSyncComplete(pending)
                                } else {
                                    // A stale revision or owner mismatch is terminal, not a transient retry.
                                    store.markSyncRejected(
                                        pending,
                                        KnowledgeNotePolicy.PERMANENT_GATEWAY_REJECTION
                                    )
                                }
                            } catch (failure: Exception) {
                                // Do not count cancellation/consent withdrawal as a delivery failure.
                                if (!isStopped && MemorySyncWorkScheduler.isEnabled(context)) {
                                    store.markSyncFailed(
                                        pending,
                                        failure.message ?: failure.javaClass.simpleName
                                    )
                                }
                                Log.w(TAG, "Memory Gateway delivery failed; queue state retained", failure)
                                break
                            }
                        }
                    }
                } finally {
                    activeGateway = null
                }
            }

            val deadLetters = runCatching { store.deadLetteredSyncCount() }.getOrDefault(0)
            if (deadLetters > 0) Log.w(TAG, "Memory sync has $deadLetters quarantined local event(s)")

            if (!isStopped && MemorySyncWorkScheduler.isEnabled(context)) {
                store.nextSyncRetryAt()?.let { nextAt ->
                    MemorySyncWorkScheduler.enqueueRetry(
                        context,
                        MemorySyncWorkPolicy.nextRunDelayMillis(nextAt, System.currentTimeMillis())
                    )
                }
            }
            return Result.success()
        } catch (failure: Exception) {
            Log.e(TAG, "Memory sync worker failed; WorkManager will retry", failure)
            return Result.retry()
        } finally {
            store.close()
        }
    }

    override fun onStopped() {
        activeGateway?.close()
        activeGateway = null
        super.onStopped()
    }

    private companion object {
        const val TAG = "AutoMindAI-MemorySyncWorker"
    }
}

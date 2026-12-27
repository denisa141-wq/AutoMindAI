package com.automindai.knowledge

import android.content.Context
import android.os.Handler
import android.os.Looper
import com.automindai.DeviceEnvelope
import com.automindai.DeviceFederationModule
import com.automindai.DeviceFederationRuntime
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

/** Persists opted-in peer note updates independently of Activity lifetime. */
internal class KnowledgeFederationAdapter(
    context: Context,
    runtime: DeviceFederationRuntime,
    private val store: KnowledgeNoteStore
) : AutoCloseable {
    private val preferences = context.applicationContext.getSharedPreferences("knowledge_sync", Context.MODE_PRIVATE)
    private val executor = ThreadPoolExecutor(
        1, 1, 0L, TimeUnit.MILLISECONDS, ArrayBlockingQueue(128),
        { runnable -> Thread(runnable, "automindai-knowledge-sync").apply { isDaemon = true } },
        ThreadPoolExecutor.AbortPolicy()
    )
    private val mainHandler = Handler(Looper.getMainLooper())
    private val observers = CopyOnWriteArrayList<(String) -> Unit>()
    private val overflowNotificationPending = AtomicBoolean(false)
    private val subscription = runtime.subscribe(DeviceFederationModule.KNOWLEDGE, ::accept)

    fun observe(listener: (String) -> Unit): AutoCloseable {
        observers += listener
        return AutoCloseable { observers.remove(listener) }
    }

    private fun accept(message: DeviceEnvelope) {
        if (!preferences.getBoolean("enabled", false)) return
        val payload = message.payload
        when (message.type) {
            "memory.note.upsert" -> {
                val remoteId = payload.optString("note_id")
                val title = payload.optString("title")
                val body = payload.optString("body")
                val updatedAt = payload.optLong("updated_at", 0L)
                enqueue {
                    val result = runCatching {
                        store.upsertRemote(message.sourceDeviceId, remoteId, title, body, updatedAt)
                    }
                    publish(if (result.isSuccess) "Получена заметка от ${message.sourceDeviceId}." else
                        "Удалённая заметка отклонена: ${result.exceptionOrNull()?.message ?: "ошибка данных"}")
                }
            }
            "memory.note.tombstone" -> {
                val remoteId = payload.optString("note_id")
                enqueue {
                    val deleted = runCatching { store.deleteRemote(message.sourceDeviceId, remoteId) }.getOrDefault(false)
                    publish(if (deleted) "Удалённая заметка удалена по запросу источника." else
                        "Получено уведомление об удалении неизвестной заметки.")
                }
            }
        }
    }

    /** Bound pending database work so a noisy or compromised peer cannot grow memory without limit. */
    private fun enqueue(task: () -> Unit) {
        if (executor.isShutdown) return
        try {
            executor.execute { task() }
        } catch (_: RejectedExecutionException) {
            if (overflowNotificationPending.compareAndSet(false, true)) {
                mainHandler.post {
                    observers.forEach { listener ->
                        runCatching { listener("Очередь синхронизации заполнена; часть входящих заметок пропущена.") }
                    }
                    overflowNotificationPending.set(false)
                }
            }
        }
    }

    private fun publish(status: String) {
        mainHandler.post { observers.forEach { listener -> runCatching { listener(status) } } }
    }

    override fun close() {
        subscription.close()
        executor.shutdown()
    }
}

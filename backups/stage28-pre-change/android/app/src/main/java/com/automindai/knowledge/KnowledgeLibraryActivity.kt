package com.automindai.knowledge

import android.app.Activity
import android.content.Context
import android.net.ConnectivityManager
import android.net.Network
import android.os.Bundle
import android.util.Log
import android.view.ViewGroup
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.text.DateFormat
import java.util.Date
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.ScheduledThreadPoolExecutor
import java.util.concurrent.TimeUnit
import com.automindai.AutoMindAIApplication
import com.automindai.AndroidDeviceIdentity
import com.automindai.ai.EncryptedAiSettings
import com.automindai.DeviceFederationModule
import com.automindai.DeviceFederationRuntime
import org.json.JSONObject

/** First usable local knowledge workflow: private notes with literal keyword search. */
class KnowledgeLibraryActivity : Activity() {
    private val io = ScheduledThreadPoolExecutor(1) { runnable ->
        Thread(runnable, "automindai-knowledge-io").apply { isDaemon = true }
    }.apply {
        setExecuteExistingDelayedTasksAfterShutdownPolicy(false)
        setContinueExistingPeriodicTasksAfterShutdownPolicy(false)
    }
    private val retryLock = Any()
    private var scheduledRetry: ScheduledFuture<*>? = null
    private var scheduledRetryAtMillis = Long.MAX_VALUE
    private var retryScheduleVersion = 0L
    private lateinit var store: KnowledgeNoteStore
    private lateinit var titleInput: EditText
    private lateinit var bodyInput: EditText
    private lateinit var searchInput: EditText
    private lateinit var notesContainer: LinearLayout
    private lateinit var status: TextView
    private lateinit var syncToggle: CheckBox
    private lateinit var federation: DeviceFederationRuntime
    private lateinit var knowledgeFederation: KnowledgeFederationAdapter
    private var federationSubscription: AutoCloseable? = null
    private var networkCallback: ConnectivityManager.NetworkCallback? = null
    private val syncPreferences by lazy { getSharedPreferences("knowledge_sync", MODE_PRIVATE) }
    private val primary by lazy { getColor(com.automindai.R.color.automind_text_primary) }
    private val secondary by lazy { getColor(com.automindai.R.color.automind_text_secondary) }
    private val surface by lazy { getColor(com.automindai.R.color.automind_surface) }
    private val accent by lazy { getColor(com.automindai.R.color.automind_accent_bright) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val app = application as AutoMindAIApplication
        store = app.knowledgeNoteStore
        federation = app.deviceFederation
        knowledgeFederation = app.knowledgeFederation
        federationSubscription = knowledgeFederation.observe { message ->
            if (!isFinishing && !isDestroyed) {
                status.text = message
                refreshNotes()
            }
        }

        fun text(value: String, size: Float = 14f, color: Int = primary) =
            TextView(this).apply {
                text = value
                textSize = size
                setTextColor(color)
                setPadding(0, 6, 0, 6)
            }

        fun field(hintText: String, multiline: Boolean = false) =
            EditText(this).apply {
                hint = hintText
                setTextColor(primary)
                setHintTextColor(secondary)
                setPadding(14, 10, 14, 10)
                if (multiline) {
                    minLines = 4
                    maxLines = 10
                    gravity = android.view.Gravity.TOP
                } else {
                    setSingleLine(true)
                }
                background = android.graphics.drawable.GradientDrawable().apply {
                    setColor(surface)
                    setStroke(1, accent)
                    cornerRadius = 14f
                }
            }

        fun button(label: String, action: () -> Unit) =
            Button(this).apply {
                text = label
                isAllCaps = false
                setOnClickListener { action() }
            }

        val content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(18, 18, 18, 24)
            setBackgroundColor(getColor(com.automindai.R.color.automind_background))
        }
        content.addView(text("Локальная база знаний", 24f))
        content.addView(text(
            "Заметки хранятся в приватной базе приложения. Поиск выполняется по словам; " +
                "семантический поиск пока не реализован. Обмен заметками с выбранным устройством доступен по явному включению.",
            13f,
            secondary
        ))
        content.addView(text("Новая заметка", 17f))
        syncToggle = CheckBox(this).apply {
            text = "Синхронизировать заметки с выбранным устройством"
            isChecked = syncPreferences.getBoolean("enabled", false)
            setTextColor(primary)
            textSize = 13f
            setOnCheckedChangeListener { _, checked ->
                syncPreferences.edit().putBoolean("enabled", checked).apply()
                if (checked) io.execute { flushMemorySyncQueue() }
                else cancelScheduledMemorySyncRetry()
            }
        }
        content.addView(syncToggle)
        content.addView(text("Передача выполняется через TLS; сквозное шифрование заметок пока не реализовано. По умолчанию синхронизация выключена.", 12f, secondary))
        titleInput = field("Название")
        content.addView(titleInput)
        bodyInput = field("Текст заметки", multiline = true)
        content.addView(bodyInput)
        content.addView(button("Сохранить заметку") { saveNote() })
        content.addView(text("Поиск по заметкам", 17f))
        searchInput = field("Введите слово или фразу")
        content.addView(searchInput)
        content.addView(button("Найти") { refreshNotes() })
        content.addView(button("Показать все") {
            searchInput.setText("")
            refreshNotes()
        })
        status = text("Загрузка заметок…", 12f, secondary)
        content.addView(status)
        notesContainer = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        content.addView(notesContainer)

        val scroll = ScrollView(this).apply {
            isFillViewport = true
            addView(content)
        }
        setContentView(scroll)
        refreshNotes()
        io.execute { flushMemorySyncQueue() }
        registerMemorySyncNetworkCallback()
    }

    private fun registerMemorySyncNetworkCallback() {
        val manager = getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager ?: return
        val callback = object : ConnectivityManager.NetworkCallback() {
            override fun onAvailable(network: Network) {
                if (!isFinishing && !isDestroyed) {
                    runCatching { io.execute { flushMemorySyncQueue() } }
                }
            }
        }
        runCatching {
            manager.registerDefaultNetworkCallback(callback)
            networkCallback = callback
        }
    }

    private fun flushMemorySyncQueue() {
        // The user-facing sync switch is the consent boundary for all outbound note sync.
        // Re-check it for each item so disabling sync stops the remainder of a queued batch.
        if (!syncPreferences.getBoolean("enabled", false)) {
            cancelScheduledMemorySyncRetry()
            return
        }
        val settings = EncryptedAiSettings(this)
        val endpoint = settings.readMemoryGatewayUrl()
        val token = runCatching { settings.readMemoryGatewayToken() }.getOrDefault("")
        if (RemoteSemanticMemoryGateway.validateBaseUrl(endpoint) != null || token.isBlank()) return
        val deviceId = AndroidDeviceIdentity(this).getOrCreate()
        runCatching {
            RemoteSemanticMemoryGateway(endpoint, token).use { gateway ->
                for (pending in store.pendingSync(100)) {
                    if (!syncPreferences.getBoolean("enabled", false)) break
                    try {
                        val accepted = when (pending.operation) {
                            "upsert" -> gateway.upsert(
                                pending.noteUuid, deviceId, pending.title, pending.body, pending.updatedAt
                            )
                            "delete" -> gateway.delete(pending.noteUuid, deviceId, pending.updatedAt)
                            else -> false
                        }
                        if (accepted) {
                            store.markSyncComplete(pending.noteUuid)
                        } else {
                            // Stale revisions and owner mismatches are terminal, not network retries.
                            store.markSyncRejected(
                                pending.noteUuid,
                                "Gateway rejected stale revision or note owner mismatch"
                            )
                        }
                    } catch (failure: Exception) {
                        store.markSyncFailed(
                            pending.noteUuid,
                            failure.message ?: failure.javaClass.simpleName
                        )
                        // A transport/backend failure is retried later with persistent backoff.
                        break
                    }
                }
            }
        }.onFailure { failure ->
            Log.w(TAG, "Memory Gateway sync batch failed", failure)
        }

        val deadLetters = runCatching { store.deadLetteredSyncCount() }.getOrDefault(0)
        if (deadLetters > 0) {
            Log.w(TAG, "Memory Gateway sync has $deadLetters quarantined local event(s)")
        }
        scheduleNextMemorySyncRetry()
    }

    private fun scheduleNextMemorySyncRetry() {
        if (!syncPreferences.getBoolean("enabled", false)) {
            cancelScheduledMemorySyncRetry()
            return
        }
        val nextAt = runCatching { store.nextSyncRetryAt() }.getOrNull()
        if (nextAt == null) {
            cancelScheduledMemorySyncRetry()
            return
        }
        val delayMillis = (nextAt - System.currentTimeMillis()).coerceAtLeast(1_000L)
        synchronized(retryLock) {
            val current = scheduledRetry
            if (current != null && !current.isDone && scheduledRetryAtMillis <= nextAt) return
            current?.cancel(false)
            scheduledRetryAtMillis = nextAt
            retryScheduleVersion += 1
            val generation = retryScheduleVersion
            try {
                scheduledRetry = io.schedule({
                    synchronized(retryLock) {
                        if (retryScheduleVersion == generation) {
                            scheduledRetry = null
                            scheduledRetryAtMillis = Long.MAX_VALUE
                        }
                    }
                    flushMemorySyncQueue()
                }, delayMillis, TimeUnit.MILLISECONDS)
            } catch (_: RejectedExecutionException) {
                scheduledRetry = null
                scheduledRetryAtMillis = Long.MAX_VALUE
            }
        }
    }

    private fun cancelScheduledMemorySyncRetry() {
        synchronized(retryLock) {
            retryScheduleVersion += 1
            scheduledRetry?.cancel(false)
            scheduledRetry = null
            scheduledRetryAtMillis = Long.MAX_VALUE
        }
    }

    private fun saveNote() {
        val title = titleInput.text.toString()
        val body = bodyInput.text.toString()
        val syncEnabled = syncToggle.isChecked
        val error = KnowledgeNotePolicy.validate(title, body)
        if (error != null) {
            status.text = error
            return
        }
        status.text = "Сохранение…"
        io.execute {
            runCatching { store.save(title, body) }
                .onSuccess { noteId ->
                    val synchronized = syncEnabled && syncPreferences.getBoolean("enabled", false) &&
                        federation.sendToConfiguredTarget(
                        DeviceFederationModule.KNOWLEDGE,
                        "memory.note.upsert",
                        JSONObject().put("note_id", noteId.toString())
                            .put("title", title.trim()).put("body", body.trim())
                            .put("updated_at", System.currentTimeMillis())
                    )
                    flushMemorySyncQueue()
                    runOnUiThread {
                        if (isFinishing || isDestroyed) return@runOnUiThread
                        titleInput.setText("")
                        bodyInput.setText("")
                        status.text = when {
                            !syncEnabled -> "Заметка сохранена локально."
                            synchronized -> "Заметка передана в соединение; подтверждение Gateway ожидается."
                            else -> "Заметка сохранена локально; сеть не подключена или целевое устройство не задано."
                        }
                        refreshNotes()
                    }
                }
                .onFailure { failure ->
                    runOnUiThread {
                        if (!isFinishing && !isDestroyed) {
                            status.text = "Не удалось сохранить: ${failure.message ?: "ошибка базы данных"}"
                        }
                    }
                }
        }
    }

    private fun refreshNotes() {
        val query = searchInput.text.toString()
        io.execute {
            runCatching { store.search(query) }
                .onSuccess { notes ->
                    runOnUiThread {
                        if (isFinishing || isDestroyed) return@runOnUiThread
                        notesContainer.removeAllViews()
                        status.text = if (notes.isEmpty()) {
                            "Заметок не найдено."
                        } else {
                            "Найдено заметок: ${notes.size}"
                        }
                        notes.forEach { note ->
                            val card = LinearLayout(this).apply {
                                orientation = LinearLayout.VERTICAL
                                setPadding(14, 12, 14, 12)
                                background = android.graphics.drawable.GradientDrawable().apply {
                                    setColor(surface)
                                    setStroke(1, getColor(com.automindai.R.color.automind_border))
                                    cornerRadius = 16f
                                }
                            }
                            card.addView(TextView(this).apply {
                                text = note.title
                                textSize = 16f
                                setTextColor(primary)
                                setTypeface(typeface, android.graphics.Typeface.BOLD)
                            })
                            card.addView(TextView(this).apply {
                                text = note.body
                                textSize = 14f
                                setTextColor(secondary)
                                maxLines = 6
                            })
                            card.addView(TextView(this).apply {
                                text = DateFormat.getDateTimeInstance().format(Date(note.updatedAt))
                                textSize = 11f
                                setTextColor(secondary)
                            })
                            card.addView(Button(this).apply {
                                text = "Удалить"
                                isAllCaps = false
                                setOnClickListener { deleteNote(note) }
                            })
                            notesContainer.addView(card, LinearLayout.LayoutParams(
                                ViewGroup.LayoutParams.MATCH_PARENT,
                                ViewGroup.LayoutParams.WRAP_CONTENT
                            ).apply { bottomMargin = 10 })
                        }
                    }
                }
                .onFailure { failure ->
                    runOnUiThread {
                        if (!isFinishing && !isDestroyed) {
                            status.text = "Ошибка чтения базы: ${failure.message ?: "неизвестная ошибка"}"
                        }
                    }
                }
        }
    }

    private fun deleteNote(note: KnowledgeNote) {
        val syncEnabled = syncToggle.isChecked
        io.execute {
            if (note.originDeviceId.isBlank()) store.enqueueDelete(note)
            val deleted = runCatching { store.delete(note.id) }.getOrDefault(false)
            if (deleted) flushMemorySyncQueue()
            val synchronized = deleted && syncEnabled &&
                syncPreferences.getBoolean("enabled", false) && note.originDeviceId.isBlank() &&
                federation.sendToConfiguredTarget(
                    DeviceFederationModule.KNOWLEDGE,
                    "memory.note.tombstone",
                    JSONObject().put("note_id", note.id.toString())
                )
            runOnUiThread {
                if (!isFinishing && !isDestroyed) {
                    status.text = when {
                        !deleted -> "Заметка не найдена."
                        synchronized -> "Заметка удалена локально; уведомление передано в соединение, подтверждение ожидается."
                        else -> "Заметка удалена локально."
                    }
                    refreshNotes()
                }
            }
        }
    }

    override fun onDestroy() {
        federationSubscription?.close()
        networkCallback?.let { callback ->
            val manager = getSystemService(Context.CONNECTIVITY_SERVICE) as? ConnectivityManager
            runCatching { manager?.unregisterNetworkCallback(callback) }
        }
        cancelScheduledMemorySyncRetry()
        io.shutdownNow()
        super.onDestroy()
    }

    private companion object {
        const val TAG = "AutoMindAI-MemorySync"
    }
}

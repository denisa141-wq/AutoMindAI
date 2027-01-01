package com.automindai.knowledge

import com.automindai.R
import android.app.Activity
import android.os.Bundle
import android.view.ViewGroup
import android.widget.Button
import android.widget.CheckBox
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.text.DateFormat
import java.util.Date
import java.util.concurrent.Executors
import com.automindai.AutoMindAIApplication
import com.automindai.DeviceFederationModule
import com.automindai.DeviceFederationRuntime
import org.json.JSONObject

/** First usable local knowledge workflow: private notes with literal keyword search. */
class KnowledgeLibraryActivity : Activity() {
    private val io = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "automindai-knowledge-io").apply { isDaemon = true }
    }
    private lateinit var store: KnowledgeNoteStore
    private lateinit var titleInput: EditText
    private lateinit var bodyInput: EditText
    private lateinit var searchInput: EditText
    private lateinit var notesContainer: LinearLayout
    private lateinit var status: TextView
    private lateinit var syncQueueStatus: TextView
    private lateinit var syncToggle: CheckBox
    private lateinit var federation: DeviceFederationRuntime
    private lateinit var knowledgeFederation: KnowledgeFederationAdapter
    private var federationSubscription: AutoCloseable? = null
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
                MemorySyncWorkScheduler.setEnabled(this@KnowledgeLibraryActivity, checked)
            }
        }
        content.addView(syncToggle)
        content.addView(button("Повторить временные ошибки синхронизации") { retryQuarantinedSync() })
        content.addView(text("Повторяются только события, исчерпавшие временные попытки. Окончательные отказы Gateway не переотправляются автоматически.", 12f, secondary))
        syncQueueStatus = text("Карантин синхронизации: проверка…", 12f, secondary)
        content.addView(syncQueueStatus)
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
        refreshSyncQueueStatus()
    }

    private fun refreshSyncQueueStatus() {
        io.execute {
            val total = runCatching { store.deadLetteredSyncCount() }.getOrDefault(0)
            val retryable = runCatching { store.retryableDeadLetteredSyncCount() }.getOrDefault(0)
            val terminal = (total - retryable).coerceAtLeast(0)
            runOnUiThread {
                if (!isFinishing && !isDestroyed) {
                    syncQueueStatus.text = getString(R.string.knowledge_library_activity_17, retryable, terminal)
                }
            }
        }
    }

    private fun retryQuarantinedSync() {
        io.execute {
            val result = runCatching { store.retryQuarantinedTransientEvents() }
            val released = result.getOrDefault(0)
            if (result.isSuccess && released > 0 && syncPreferences.getBoolean("enabled", false)) {
                MemorySyncWorkScheduler.enqueueNow(applicationContext)
            }
            runOnUiThread {
                if (isFinishing || isDestroyed) return@runOnUiThread
                status.text = when {
                    result.isFailure -> "Не удалось вернуть события в очередь: ${result.exceptionOrNull()?.message ?: "ошибка базы данных"}"
                    released == 0 -> "Нет временных событий для повторной отправки. Окончательные отказы Gateway сохранены в карантине."
                    syncPreferences.getBoolean("enabled", false) -> "Возвращено в очередь событий: $released. Запущена фоновая синхронизация."
                    else -> "Возвращено в очередь событий: $released. Передача начнётся после включения синхронизации."
                }
                refreshSyncQueueStatus()
            }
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
                    if (syncPreferences.getBoolean("enabled", false)) {
                        MemorySyncWorkScheduler.enqueuePending(applicationContext)
                    }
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
                            status.text = getString(R.string.knowledge_library_activity_16, failure.message ?: getString(R.string.knowledge_library_activity_15))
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
                            status.text = getString(R.string.knowledge_library_activity_14, failure.message ?: getString(R.string.knowledge_library_activity_13))
                        }
                    }
                }
        }
    }

    private fun deleteNote(note: KnowledgeNote) {
        val syncEnabled = syncToggle.isChecked
        io.execute {
            // The local delete and its Gateway tombstone are committed atomically by the store.
            val deleted = runCatching { store.delete(note.id) }.getOrDefault(false)
            if (deleted && syncPreferences.getBoolean("enabled", false)) {
                MemorySyncWorkScheduler.enqueuePending(applicationContext)
            }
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
        io.shutdownNow()
        super.onDestroy()
    }

}

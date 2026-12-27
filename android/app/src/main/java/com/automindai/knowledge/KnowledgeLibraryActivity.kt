package com.automindai.knowledge

import android.app.Activity
import android.os.Bundle
import android.view.ViewGroup
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.text.DateFormat
import java.util.Date
import java.util.concurrent.Executors

/** First usable local knowledge workflow: private notes with literal keyword search. */
class KnowledgeLibraryActivity : Activity() {
    private val io = Executors.newSingleThreadExecutor()
    private lateinit var store: KnowledgeNoteStore
    private lateinit var titleInput: EditText
    private lateinit var bodyInput: EditText
    private lateinit var searchInput: EditText
    private lateinit var notesContainer: LinearLayout
    private lateinit var status: TextView
    private val primary by lazy { getColor(com.automindai.R.color.automind_text_primary) }
    private val secondary by lazy { getColor(com.automindai.R.color.automind_text_secondary) }
    private val surface by lazy { getColor(com.automindai.R.color.automind_surface) }
    private val accent by lazy { getColor(com.automindai.R.color.automind_accent_bright) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        store = KnowledgeNoteStore(this)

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
                "семантический поиск и серверная синхронизация пока не подключены.",
            13f,
            secondary
        ))
        content.addView(text("Новая заметка", 17f))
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
    }

    private fun saveNote() {
        val title = titleInput.text.toString()
        val body = bodyInput.text.toString()
        val error = KnowledgeNotePolicy.validate(title, body)
        if (error != null) {
            status.text = error
            return
        }
        status.text = "Сохранение…"
        io.execute {
            runCatching { store.save(title, body) }
                .onSuccess {
                    runOnUiThread {
                        if (isFinishing || isDestroyed) return@runOnUiThread
                        titleInput.setText("")
                        bodyInput.setText("")
                        status.text = "Заметка сохранена локально."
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
                                setOnClickListener { deleteNote(note.id) }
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

    private fun deleteNote(id: Long) {
        io.execute {
            val deleted = runCatching { store.delete(id) }.getOrDefault(false)
            runOnUiThread {
                if (!isFinishing && !isDestroyed) {
                    status.text = if (deleted) "Заметка удалена." else "Заметка не найдена."
                    refreshNotes()
                }
            }
        }
    }

    override fun onDestroy() {
        io.execute { store.close() }
        io.shutdown()
        super.onDestroy()
    }
}

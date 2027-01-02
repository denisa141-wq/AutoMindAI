package com.automindai

import android.app.Activity
import android.os.Bundle
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.json.JSONObject

/** Read-only Android monitor for allowlisted DevAgent federation events. */
class DevAgentActivity : Activity() {
    private lateinit var connectionStatus: TextView
    private lateinit var eventLog: TextView
    private var eventSubscription: AutoCloseable? = null
    private var statusSubscription: AutoCloseable? = null
    private var errorSubscription: AutoCloseable? = null
    private val eventLines = ArrayDeque<String>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val primary = getColor(R.color.automind_text_primary)
        val secondary = getColor(R.color.automind_text_secondary)
        val accent = getColor(R.color.automind_accent_bright)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(22, 24, 22, 24)
            setBackgroundColor(getColor(R.color.automind_background))
        }
        fun label(value: String, size: Float = 14f, color: Int = primary) {
            root.addView(TextView(this).apply {
                text = value
                textSize = size
                setTextColor(color)
                setPadding(0, 8, 0, 8)
            })
        }
        fun action(title: String, callback: () -> Unit) {
            root.addView(Button(this).apply {
                text = title
                isAllCaps = false
                setOnClickListener { callback() }
            })
        }

        label("DevAgent · монитор агентов", 22f)
        label("Экран показывает только разрешённые события Device Gateway. Он не запускает shell-команды, не читает произвольные файлы и не выполняет код на телефоне.", 13f, secondary)
        label("Соединение", 16f)
        connectionStatus = TextView(this).apply {
            text = "Проверка состояния…"
            textSize = 14f
            setTextColor(accent)
        }
        root.addView(connectionStatus)
        label("События", 16f)
        eventLog = TextView(this).apply {
            text = "Ожидание agent.status, agent.capabilities, agent.knowledge.proposal и agent.validation.result.\n"
            textSize = 13f
            setTextColor(primary)
            setTextIsSelectable(true)
            setPadding(12, 12, 12, 12)
            setBackgroundColor(getColor(R.color.automind_surface))
        }
        root.addView(eventLog)
        action("Очистить журнал") {
            eventLines.clear()
            renderEvents()
        }
        action("Назад") { finish() }
        setContentView(ScrollView(this).apply { addView(root) })

        val app = application as? AutoMindAIApplication ?: return
        eventSubscription = app.deviceFederation.subscribe(DeviceFederationModule.AGENTS, ::onAgentEvent)
        statusSubscription = app.deviceFederation.observeStatus { value ->
            runOnUiThread { if (!isFinishing && !isDestroyed) connectionStatus.text = value }
        }
        errorSubscription = app.deviceFederation.observeErrors { value -> appendEvent("Ошибка шлюза: $value") }
    }

    private fun onAgentEvent(envelope: DeviceEnvelope) {
        val payload = runCatching { JSONObject(envelope.payload.toString()).toString(2) }
            .getOrElse { "{}" }
            .take(MAX_PAYLOAD_CHARS)
        appendEvent("${envelope.type} · от ${envelope.sourceDeviceId}\n$payload")
    }

    private fun appendEvent(value: String) {
        runOnUiThread {
            if (isFinishing || isDestroyed) return@runOnUiThread
            eventLines.addFirst(value.take(MAX_EVENT_CHARS))
            while (eventLines.size > MAX_EVENTS) eventLines.removeLast()
            renderEvents()
        }
    }

    private fun renderEvents() {
        eventLog.text = if (eventLines.isEmpty()) "Журнал пуст. Ожидание событий DevAgent."
        else eventLines.joinToString("\n\n──────────────\n\n")
    }

    override fun onDestroy() {
        eventSubscription?.close()
        statusSubscription?.close()
        errorSubscription?.close()
        eventSubscription = null
        statusSubscription = null
        errorSubscription = null
        super.onDestroy()
    }

    companion object {
        private const val MAX_EVENTS = 100
        private const val MAX_EVENT_CHARS = 4_000
        private const val MAX_PAYLOAD_CHARS = 3_000
    }
}
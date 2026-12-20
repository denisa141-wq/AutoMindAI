package com.automindai

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.speech.RecognizerIntent
import android.speech.SpeechRecognizer
import android.speech.tts.TextToSpeech
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.HorizontalScrollView
import android.widget.ScrollView
import android.widget.TextView
import com.automindai.ai.EncryptedAiSettings
import com.automindai.ai.FailoverChatClient
import com.automindai.runtime.AndroidHardwareCollector
import com.automindai.runtime.AndroidHardwareSnapshot
import com.automindai.runtime.AndroidRuntimeProfile
import com.automindai.runtime.selectAndroidRuntimeProfile
import java.util.Locale
import java.util.concurrent.Executors
import org.json.JSONObject

class MainActivity : Activity(), TextToSpeech.OnInitListener {
    private val executor = Executors.newSingleThreadExecutor()
    private lateinit var cloudUrl: EditText
    private lateinit var cloudModel: EditText
    private lateinit var apiKey: EditText
    private lateinit var localUrl: EditText
    private lateinit var localModel: EditText
    private lateinit var message: EditText
    private lateinit var wsEndpoint: EditText
    private lateinit var wsMessage: EditText
    private lateinit var wsStatus: TextView
    private lateinit var output: TextView
    private lateinit var emotionStatus: TextView
    private val moodAnalyzer = ConversationMoodAnalyzer()
    private lateinit var settings: EncryptedAiSettings
    private lateinit var socket: ChatSocketClient
    private lateinit var tts: TextToSpeech
    private var ttsReady = false

    companion object {
        private const val AUDIO_PERMISSION_REQUEST = 410
        private const val SPEECH_REQUEST = 411
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = EncryptedAiSettings(this)
        val hardware = AndroidHardwareCollector.collect(this)
        val profile = hardware.selectAndroidRuntimeProfile()
        buildInterface(hardware, profile)

        socket = ChatSocketClient(
            onState = { state -> runOnUiThread { wsStatus.text = state } },
            onText = { text ->
                runOnUiThread {
                    output.text = "AutoMindAI (WebSocket)\n\n$text"
                    speak(text)
                }
            },
            onError = { error -> runOnUiThread { output.text = "Ошибка WebSocket:\n$error" } }
        )
        tts = TextToSpeech(this, this)
    }

    private fun buildInterface(
        hardware: AndroidHardwareSnapshot,
        profile: AndroidRuntimeProfile
    ) {
        val bg = android.graphics.Color.rgb(5, 11, 22)
        val panel = android.graphics.Color.rgb(10, 20, 36)
        val elevated = android.graphics.Color.rgb(16, 30, 50)
        val blue = android.graphics.Color.rgb(22, 140, 255)
        val cyan = android.graphics.Color.rgb(55, 184, 255)
        val white = android.graphics.Color.rgb(244, 248, 255)
        val muted = android.graphics.Color.rgb(169, 186, 208)
        val green = android.graphics.Color.rgb(34, 212, 94)

        fun card(parent: LinearLayout, padding: Int = 16): LinearLayout {
            return LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(padding, padding, padding, padding)
                background = android.graphics.drawable.GradientDrawable().apply {
                    setColor(panel)
                    setStroke(1, android.graphics.Color.rgb(36, 70, 107))
                    cornerRadius = 18f
                }
                parent.addView(this, LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                ).apply { bottomMargin = 12 })
            }
        }

        fun label(parent: LinearLayout, value: String, size: Float = 14f, color: Int = white, bold: Boolean = false) {
            parent.addView(TextView(this).apply {
                text = value
                textSize = size
                setTextColor(color)
                if (bold) setTypeface(typeface, android.graphics.Typeface.BOLD)
                setPadding(0, 3, 0, 7)
            })
        }

        fun action(parent: LinearLayout, title: String, onClick: () -> Unit): Button {
            return Button(this).apply {
                text = title
                isAllCaps = false
                setTextColor(white)
                background = android.graphics.drawable.GradientDrawable().apply {
                    setColor(elevated)
                    setStroke(1, blue)
                    cornerRadius = 22f
                }
                setOnClickListener { onClick() }
                parent.addView(this, LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                ).apply { bottomMargin = 8 })
            }
        }

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(16, 12, 16, 18)
            setBackgroundColor(bg)
        }
        val scroll = ScrollView(this).apply {
            isFillViewport = true
            setBackgroundColor(bg)
            addView(root)
        }

        val header = card(root, 14)
        label(header, "A   AutoMindAI", 25f, white, true)
        label(header, "Интеллектуальный ассистент для диагностики, анализа и тюнинга", 12f, muted)
        label(header, "ЛОКАЛЬНЫЙ ИИ  •  НЕ ПРОВЕРЕНО       ОБЛАКО  •  НЕ ПРОВЕРЕНО", 11f, cyan, true)

        val metrics = card(root, 12)
        label(metrics, "МОНИТОРИНГ УСТРОЙСТВА", 11f, cyan, true)
        label(metrics, "CPU: —     GPU: —     RAM: ${hardware.availableRamMb}/${hardware.totalRamMb} MB", 13f, white)
        label(metrics, "Ядра CPU: ${hardware.logicalCpuCores}     Профиль: ${profile.tier}", 12f, muted)
        label(metrics, "GPU inference: ${if (hardware.gpuComputeAvailable) "доступен" else "не подтверждён"}", 12f, muted)

        val navigation = card(root, 12)
        label(navigation, "РАЗДЕЛЫ AUTO MINDAI", 11f, cyan, true)
        val navScroll = HorizontalScrollView(this)
        val navRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        listOf("Главная", "Диагностика", "ECU / Flash / EEPROM", "WinOLS / Карты", "DAMOS / A2L",
            "Тюнинг", "База знаний", "Обучение ИИ", "Видео / аудио", "Система / ПК",
            "Резервные копии", "Синхронизация", "Настройки").forEach { item ->
            val button = Button(this).apply {
                text = item
                isAllCaps = false
                setTextColor(white)
                background = android.graphics.drawable.GradientDrawable().apply {
                    setColor(elevated); setStroke(1, blue); cornerRadius = 20f
                }
                setOnClickListener { output.text = "Раздел: $item\nМодуль будет открыт после подключения соответствующей рабочей панели." }
            }
            navRow.addView(button, LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { rightMargin = 8 })
        }
        navScroll.addView(navRow)
        navigation.addView(navScroll)

        val assistant = card(root, 18)
        label(assistant, "ЦИФРОВОЙ АССИСТЕНТ", 12f, cyan, true)
        val avatar = TextView(this).apply {
            text = "AutoMindAI\n3D-АВАТАР"
            gravity = Gravity.CENTER
            textSize = 25f
            setTextColor(white)
            setPadding(12, 56, 12, 56)
            background = android.graphics.drawable.GradientDrawable().apply {
                setColor(android.graphics.Color.rgb(7, 17, 31))
                setStroke(2, blue)
                cornerRadius = 18f
            }
        }
        assistant.addView(avatar, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ))
        label(assistant, "Режим аватара: ${profile.avatarMode}. Реальный 3D-рендер будет подключён к общему avatar runtime.", 12f, muted)
        emotionStatus = TextView(this).apply {
            text = "Настроение собеседника: ожидаю сообщение"
            textSize = 12f
            setTextColor(muted)
            setPadding(0, 10, 0, 2)
        }
        assistant.addView(emotionStatus)

        val status = card(root, 16)
        label(status, "СТАТУС СИСТЕМЫ", 18f, white, true)
        label(status, "● Android runtime доступен", 13f, green)
        label(status, "● Faster-Whisper: состояние не подключено", 12f, muted)
        label(status, "● Qwen3-TTS 1.7B: состояние не подключено", 12f, muted)
        label(status, "● Облачный / локальный LLM: проверка при запросе", 12f, muted)
        label(status, "● PostgreSQL + Qdrant: состояние не подключено", 12f, muted)
        label(status, "● Оркестратор C++: Android native bridge", 12f, muted)

        val task = card(root, 16)
        label(task, "ТЕКУЩАЯ ЗАДАЧА", 16f, white, true)
        label(task, "Готов к работе. Задайте запрос голосом или текстом.", 13f, muted)

        val composer = card(root, 14)
        label(composer, "ГОЛОСОВОЙ И ТЕКСТОВЫЙ ДИАЛОГ", 11f, cyan, true)
        message = EditText(this).apply {
            setTextColor(white)
            setHintTextColor(muted)
            hint = "Скажите или введите запрос…"
            minLines = 2
            maxLines = 4
            setPadding(12, 10, 12, 10)
            background = android.graphics.drawable.GradientDrawable().apply {
                setColor(elevated); setStroke(1, blue); cornerRadius = 22f
            }
        }
        composer.addView(message, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply { bottomMargin = 8 })
        action(composer, "🎙 Голосовой ввод") { startSpeechInput() }
        val send = action(composer, "Отправить запрос") { }
        send.setOnClickListener { sendToAi(send) }
        output = TextView(this).apply {
            text = "Ответы ассистента появятся здесь."
            textSize = 14f
            setTextColor(white)
            setPadding(0, 14, 0, 8)
        }
        composer.addView(output)

        val settingsPanel = card(root, 14)
        val settingsToggle = Button(this).apply { text = "Подключения и настройки ▾"; isAllCaps = false }
        settingsPanel.addView(settingsToggle)
        val settingsContent = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; visibility = View.GONE }
        settingsToggle.setOnClickListener {
            val show = settingsContent.visibility != View.VISIBLE
            settingsContent.visibility = if (show) View.VISIBLE else View.GONE
            settingsToggle.text = if (show) "Подключения и настройки ▴" else "Подключения и настройки ▾"
        }
        label(settingsContent, "Облачный и локальный ИИ", 16f, white, true)
        cloudUrl = field(settingsContent, "Cloud HTTPS URL", "https://api.openai.com/v1")
        cloudModel = field(settingsContent, "Cloud model", "gpt-4o-mini")
        apiKey = field(settingsContent, "Cloud API key (Android Keystore)", "")
        apiKey.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        localUrl = field(settingsContent, "Local OpenAI-compatible server", "http://127.0.0.1:11434/v1")
        localModel = field(settingsContent, "Local model", "qwen2.5:1.5b")
        label(settingsContent, "WebSocket-сервер", 16f, white, true)
        wsEndpoint = field(settingsContent, "Защищённый адрес сервера", "")
        wsEndpoint.hint = "wss://адрес-сервера/ws"
        wsStatus = TextView(this).apply { text = "Отключено"; setTextColor(muted) }
        settingsContent.addView(wsStatus)
        val wsButtons = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        wsButtons.addView(Button(this).apply {
            text = "Подключить"; isAllCaps = false
            setOnClickListener { connectToServer() }
        }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        wsButtons.addView(Button(this).apply {
            text = "Отключить"; isAllCaps = false
            setOnClickListener { if (::socket.isInitialized) socket.disconnect() }
        }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        settingsContent.addView(wsButtons)
        wsMessage = field(settingsContent, "Сообщение WebSocket", "")
        action(settingsContent, "Отправить через WebSocket") { sendToSocket() }
        label(settingsContent, "Диагностика устройства", 16f, white, true)
        label(settingsContent, "Android API: ${Build.VERSION.SDK_INT}\nCPU cores: ${hardware.logicalCpuCores}\nRAM: ${hardware.availableRamMb}/${hardware.totalRamMb} MB\nBattery saver: ${hardware.batterySaverEnabled}\nThermal state: ${hardware.thermalState}\nInference mode: ${profile.inferenceMode}\nParallel task limit: ${profile.maxParallelTasks}", 12f, muted)
        settingsPanel.addView(settingsContent)

        label(root, "AutoMindAI • единая визуальная система Windows / Android", 10f, muted)
        setContentView(scroll)
    }

    private fun sendToAi(send: Button) {
        val text = message.text.toString().trim()
        if (text.isEmpty()) {
            output.text = "Введите сообщение."
            return
        }
        applyConversationMood(text)
        send.isEnabled = false
        output.text = "Подключение к облачному ИИ…"
        val cloud = cloudUrl.text.toString().trim()
        val model = cloudModel.text.toString().trim()
        val key = apiKey.text.toString()
        val local = localUrl.text.toString().trim()
        val localName = localModel.text.toString().trim()
        executor.execute {
            val result = runCatching {
                if (key.isNotBlank()) settings.saveApiKey(key)
                val savedKey = runCatching { settings.readApiKey() }.getOrDefault("")
                FailoverChatClient(
                    cloud, model, if (key.isNotBlank()) key else savedKey, local, localName
                ).reply(text)
            }
            runOnUiThread {
                send.isEnabled = true
                output.text = result.fold(
                    { "Backend: ${it.backend}\n\n${it.text}" },
                    { "Оба backend недоступны:\n${it.message ?: "Неизвестная ошибка"}" }
                )
                result.getOrNull()?.let { speak(it.text) }
            }
        }
    }

    /** Estimate the user's conversational tone and publish normalized avatar controls. */
    private fun applyConversationMood(userText: String) {
        val state = moodAnalyzer.update(userText)
        if (::emotionStatus.isInitialized) {
            emotionStatus.text = "Настроение собеседника: ${state.dominant()} • адаптация аватара"
        }
        if (::socket.isInitialized) {
            val envelope = JSONObject()
                .put("type", "avatar.emotion.update")
                .put("payload", JSONObject().put("emotion", state.toJson()))
            socket.send(envelope.toString())
        }
    }

    private fun connectToServer() {
        val endpoint = wsEndpoint.text.toString().trim()
        if (!endpoint.startsWith("wss://", ignoreCase = true)) {
            output.text = "Для защиты соединения используется только wss://. Настройте TLS на сервере."
            return
        }
        socket.connect(endpoint)
    }

    private fun sendToSocket() {
        val text = wsMessage.text.toString().trim()
        if (text.isEmpty()) {
            output.text = "Введите сообщение WebSocket."
            return
        }
        applyConversationMood(text)
        val sent = socket.send(JSONObject()
            .put("type", "chat.message")
            .put("text", text)
            .put("conversation_id", "android").toString())
        output.text = if (sent) "Вы (WebSocket):\n$text" else
            "Нет соединения WebSocket. Подключитесь к серверу и повторите."
        if (sent) wsMessage.text.clear()
    }

    private fun startSpeechInput() {
        if (!SpeechRecognizer.isRecognitionAvailable(this)) {
            output.text = "На устройстве нет доступного сервиса распознавания речи."
            return
        }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), AUDIO_PERMISSION_REQUEST)
            return
        }
        val intent = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
            putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
            putExtra(RecognizerIntent.EXTRA_LANGUAGE, "ru-RU")
            putExtra(RecognizerIntent.EXTRA_PROMPT, "Говорите")
        }
        runCatching { startActivityForResult(intent, SPEECH_REQUEST) }
            .onFailure { output.text = "Не удалось запустить распознавание речи." }
    }

    override fun onRequestPermissionsResult(
        requestCode: Int, permissions: Array<out String>, grantResults: IntArray
    ) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == AUDIO_PERMISSION_REQUEST &&
            grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {
            startSpeechInput()
        }
    }

    @Deprecated("Deprecated Android callback retained for API 26 compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == SPEECH_REQUEST && resultCode == RESULT_OK) {
            val recognized = data?.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS)?.firstOrNull()
            if (!recognized.isNullOrBlank()) {
                message.setText(recognized)
                applyConversationMood(recognized)
            }
        }
    }

    override fun onInit(status: Int) {
        ttsReady = status == TextToSpeech.SUCCESS
        if (ttsReady) {
            val language = tts.setLanguage(Locale("ru", "RU"))
            if (language == TextToSpeech.LANG_MISSING_DATA || language == TextToSpeech.LANG_NOT_SUPPORTED) {
                runOnUiThread { output.text = "Русский голосовой пакет TTS недоступен. Установите русский голос в настройках Android." }
            }
        }
    }

    private fun speak(text: String) {
        if (ttsReady && text.isNotBlank()) tts.speak(text, TextToSpeech.QUEUE_FLUSH, null, "automindai_reply")
    }

    private fun field(parent: LinearLayout, label: String, value: String): EditText {
        parent.addView(TextView(this).apply { text = label; textSize = 13f })
        return EditText(this).also {
            it.setSingleLine(true)
            it.setText(value)
            parent.addView(it)
        }
    }

    override fun onDestroy() {
        if (::socket.isInitialized) socket.disconnect()
        if (::tts.isInitialized) tts.shutdown()
        executor.shutdownNow()
        super.onDestroy()
    }
}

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
    private val startupExecutor = Executors.newSingleThreadExecutor()
    private val ttsExecutor = Executors.newSingleThreadExecutor()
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
    private lateinit var hardwareSummary: TextView
    private lateinit var diagnostics: TextView
    private lateinit var settings: EncryptedAiSettings
    private lateinit var socket: ChatSocketClient
    @Volatile private var tts: TextToSpeech? = null
    @Volatile private var ttsInitStatus: Int? = null
    @Volatile private var ttsReady = false

    companion object {
        private const val AUDIO_PERMISSION_REQUEST = 410
        private const val SPEECH_REQUEST = 411
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = EncryptedAiSettings(this)
        buildInterface()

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

        // Speech service binding can stall on cold Android emulator boots.
        // Never block Activity.onCreate() on TextToSpeech initialization.
        ttsExecutor.execute {
            val engine = runCatching {
                TextToSpeech(applicationContext, this@MainActivity)
            }.getOrNull()
            if (engine != null) {
                if (isFinishing || isDestroyed) {
                    engine.shutdown()
                } else {
                    runOnUiThread {
                        if (isFinishing || isDestroyed) {
                            engine.shutdown()
                        } else {
                            tts = engine
                            ttsInitStatus?.let { configureTts(engine, it) }
                        }
                    }
                }
            }
        }

        // Hardware/service queries may involve slow Binder calls. Collect them
        // after the first frame so the main screen remains immediately usable.
        startupExecutor.execute {
            val hardware = runCatching { AndroidHardwareCollector.collect(this) }.getOrNull()
            if (hardware != null) {
                val profile = hardware.selectAndroidRuntimeProfile()
                runOnUiThread {
                    if (!isFinishing && !isDestroyed) updateHardwareInfo(hardware, profile)
                }
            }
        }
    }

    private fun buildInterface() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 24, 32, 24)
        }
        val scroll = ScrollView(this).apply { addView(root) }
        root.addView(TextView(this).apply {
            text = "AutoMindAI"
            textSize = 26f
        })
        hardwareSummary = TextView(this).apply {
            text = "API ${Build.VERSION.SDK_INT} • Сбор характеристик устройства…"
            textSize = 14f
        }
        root.addView(hardwareSummary)

        val diagnosticsToggle = Button(this).apply { text = "Диагностика устройства  ▾" }
        diagnostics = TextView(this).apply {
            contentDescription = "device-diagnostics"
            text = "Сбор диагностических данных…"
            visibility = View.GONE
            textSize = 13f
        }
        diagnosticsToggle.setOnClickListener {
            val show = diagnostics.visibility != View.VISIBLE
            diagnostics.visibility = if (show) View.VISIBLE else View.GONE
            diagnosticsToggle.text = if (show) "Диагностика устройства  ▴" else "Диагностика устройства  ▾"
        }
        root.addView(diagnosticsToggle)
        root.addView(diagnostics)

        root.addView(TextView(this).apply { text = "Облачный и локальный ИИ"; textSize = 18f })
        cloudUrl = field(root, "Cloud HTTPS URL", "https://api.openai.com/v1")
        cloudModel = field(root, "Cloud model", "gpt-4o-mini")
        apiKey = field(root, "Cloud API key (хранится в Android Keystore)", "")
        apiKey.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        localUrl = field(root, "Local OpenAI-compatible server (loopback only)", "http://127.0.0.1:11434/v1")
        localModel = field(root, "Local model", "qwen2.5:1.5b")
        message = field(root, "Сообщение", "")
        message.hint = "Введите сообщение…"
        message.minLines = 2
        message.maxLines = 4

        val send = Button(this).apply { text = "Отправить" }
        root.addView(send)
        send.setOnClickListener { sendToAi(send) }

        root.addView(TextView(this).apply { text = "WebSocket-сервер"; textSize = 18f })
        wsEndpoint = field(root, "Защищённый адрес сервера", "")
        wsEndpoint.hint = "wss://адрес-сервера/ws"
        wsStatus = TextView(this).apply { text = "Отключено"; textSize = 13f }
        root.addView(wsStatus)
        val socketButtons = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        socketButtons.addView(Button(this).apply {
            text = "Подключить"
            setOnClickListener { connectToServer() }
        }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        socketButtons.addView(Button(this).apply {
            text = "Отключить"
            setOnClickListener { if (::socket.isInitialized) socket.disconnect() }
        }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        root.addView(socketButtons)
        wsMessage = field(root, "Сообщение WebSocket", "")
        val wsSend = Button(this).apply { text = "Отправить на сервер" }
        root.addView(wsSend)
        wsSend.setOnClickListener { sendToSocket() }

        root.addView(Button(this).apply {
            text = "Голосовой ввод"
            setOnClickListener { startSpeechInput() }
        })
        output = TextView(this).apply {
            text = "Облако используется первым. При ошибке выполняется попытка локального сервера. Для локального режима нужен запущенный OpenAI-compatible inference server и загруженная модель."
            textSize = 15f
            setPadding(0, 24, 0, 16)
        }
        root.addView(output)
        setContentView(scroll)
    }

    private fun sendToAi(send: Button) {
        val text = message.text.toString().trim()
        if (text.isEmpty()) {
            output.text = "Введите сообщение."
            return
        }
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
            if (!recognized.isNullOrBlank()) message.setText(recognized)
        }
    }

    override fun onInit(status: Int) {
        ttsInitStatus = status
        runOnUiThread {
            tts?.let { configureTts(it, status) }
        }
    }

    private fun configureTts(engine: TextToSpeech, status: Int) {
        if (engine !== tts || isFinishing || isDestroyed) return
        ttsReady = status == TextToSpeech.SUCCESS
        if (!ttsReady) return
        val language = engine.setLanguage(Locale("ru", "RU"))
        if (language == TextToSpeech.LANG_MISSING_DATA || language == TextToSpeech.LANG_NOT_SUPPORTED) {
            output.text = "Русский голосовой пакет TTS недоступен. Установите русский голос в настройках Android."
        }
    }

    private fun speak(text: String) {
        val engine = tts
        if (ttsReady && engine != null && text.isNotBlank()) {
            engine.speak(text, TextToSpeech.QUEUE_FLUSH, null, "automindai_reply")
        }
    }

    private fun updateHardwareInfo(
        hardware: AndroidHardwareSnapshot,
        profile: AndroidRuntimeProfile
    ) {
        hardwareSummary.text =
            "API ${Build.VERSION.SDK_INT} • CPU ${hardware.logicalCpuCores} • RAM ${hardware.availableRamMb}/${hardware.totalRamMb} MB\n" +
            "Профиль: ${profile.tier} • Аватар: ${profile.avatarMode}\n" +
            "GPU inference: ${hardware.gpuComputeAvailable}"
        diagnostics.text = buildString {
            appendLine("Android API: ${Build.VERSION.SDK_INT}")
            appendLine("CPU cores: ${hardware.logicalCpuCores}")
            appendLine("RAM total: ${hardware.totalRamMb} MB")
            appendLine("RAM available: ${hardware.availableRamMb} MB")
            appendLine("Battery saver: ${hardware.batterySaverEnabled}")
            appendLine("Thermal state: ${hardware.thermalState}")
            appendLine("Performance tier: ${profile.tier}")
            appendLine("Avatar mode: ${profile.avatarMode}")
            appendLine("Inference mode: ${profile.inferenceMode}")
            appendLine("Parallel task limit: ${profile.maxParallelTasks}")
            appendLine("Local model memory budget: ${profile.maxLocalModelMemoryMb} MB")
            appendLine("Heavy background tasks: ${profile.allowBackgroundHeavyTasks}")
        }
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
        ttsReady = false
        tts?.shutdown()
        tts = null
        executor.shutdownNow()
        startupExecutor.shutdownNow()
        ttsExecutor.shutdownNow()
        super.onDestroy()
    }
}

package com.automindai

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Bundle
import android.speech.RecognizerIntent
import android.speech.SpeechRecognizer
import android.speech.tts.TextToSpeech
import android.view.Gravity
import android.view.inputmethod.EditorInfo
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import org.json.JSONObject
import java.util.Locale
import com.automindai.runtime.AndroidHardwareCollector
import com.automindai.runtime.selectAndroidRuntimeProfile
import com.automindai.runtime.toTelemetryJson

class MainActivity : Activity(), TextToSpeech.OnInitListener {
    private lateinit var endpointInput: EditText
    private lateinit var statusView: TextView
    private lateinit var transcript: LinearLayout
    private lateinit var messageInput: EditText
    private lateinit var socket: ChatSocketClient
    private lateinit var tts: TextToSpeech
    private var ttsReady = false

    companion object {
        private const val AUDIO_PERMISSION_REQUEST = 410
        private const val SPEECH_REQUEST = 411
        private const val PREFS = "automindai_android"
        private const val ENDPOINT_KEY = "websocket_endpoint"
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        socket = ChatSocketClient(
            onState = { state -> runOnUiThread { statusView.text = state } },
            onText = { text -> runOnUiThread { appendMessage("AutoMindAI", text, true) } },
            onError = { error -> runOnUiThread { appendMessage("Система", error, false) } }
        )
        tts = TextToSpeech(this, this)
        buildInterface()
        endpointInput.setText(getSharedPreferences(PREFS, MODE_PRIVATE).getString(ENDPOINT_KEY, ""))
        appendMessage("AutoMindAI", "Мобильный клиент запущен. Укажите защищённый WebSocket-адрес сервера (wss://), затем нажмите «Подключить».", true)
        appendMessage("Диагностика устройства", buildRuntimeReport(), false)
    }

    private fun buildInterface() {
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(20, 24, 20, 16)
            setBackgroundColor(0xFFF3F5F8.toInt())
        }
        root.addView(TextView(this).apply {
            text = "AutoMindAI"
            textSize = 26f
            setTextColor(0xFF17243A.toInt())
            gravity = Gravity.CENTER_VERTICAL
        }, matchWrap())
        statusView = TextView(this).apply {
            text = "Отключено"
            textSize = 13f
            setPadding(0, 6, 0, 12)
        }
        root.addView(statusView, matchWrap())
        endpointInput = EditText(this).apply {
            hint = "wss://адрес-сервера/ws"
            setSingleLine(true)
            textSize = 14f
        }
        root.addView(endpointInput, matchWrap())
        val connectionRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        connectionRow.addView(Button(this).apply {
            text = "Подключить"
            setOnClickListener { connectToServer() }
        }, weightWrap())
        connectionRow.addView(Button(this).apply {
            text = "Отключить"
            setOnClickListener { socket.disconnect() }
        }, weightWrap())
        root.addView(connectionRow, matchWrap())

        val scroll = ScrollView(this).apply {
            isFillViewport = true
            setBackgroundColor(0xFFFFFFFF.toInt())
        }
        transcript = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(12, 12, 12, 12)
        }
        scroll.addView(transcript)
        root.addView(scroll, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
        ))

        val inputRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        messageInput = EditText(this).apply {
            hint = "Введите сообщение…"
            textSize = 15f
            maxLines = 3
            imeOptions = EditorInfo.IME_ACTION_SEND
            setOnEditorActionListener { _, action, _ ->
                if (action == EditorInfo.IME_ACTION_SEND) { sendMessage(); true } else false
            }
        }
        inputRow.addView(messageInput, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        inputRow.addView(Button(this).apply {
            text = "Отправить"
            setOnClickListener { sendMessage() }
        })
        root.addView(inputRow, matchWrap())
        root.addView(Button(this).apply {
            text = "Голосовой ввод"
            setOnClickListener { startSpeechInput() }
        }, matchWrap())
        setContentView(root)
    }

    private fun buildRuntimeReport(): String {
        val hardware = AndroidHardwareCollector.collect(this)
        val profile = hardware.selectAndroidRuntimeProfile()
        return buildString {
            appendLine("Android API: ${android.os.Build.VERSION.SDK_INT}")
            appendLine("CPU cores: ${hardware.logicalCpuCores}")
            appendLine("RAM total: ${hardware.totalRamMb} MB")
            appendLine("RAM available: ${hardware.availableRamMb} MB")
            appendLine("Battery saver: ${hardware.batterySaverEnabled}")
            appendLine("Power source known: ${hardware.powerStateKnown}")
            appendLine("On battery: ${hardware.onBattery}")
            appendLine("Thermal state: ${hardware.thermalState}")
            appendLine("GPU inference: ${hardware.gpuComputeAvailable}")
            appendLine("Performance tier: ${profile.tier}")
            appendLine("Avatar mode: ${profile.avatarMode}")
            appendLine("Inference mode: ${profile.inferenceMode}")
            appendLine("Parallel task limit: ${profile.maxParallelTasks}")
            appendLine("Local model memory budget: ${profile.maxLocalModelMemoryMb} MB")
            appendLine("Heavy background tasks: ${profile.allowBackgroundHeavyTasks}")
            appendLine("Reduce animation: ${profile.reduceAnimationRate}")
            appendLine("Telemetry:")
            append(hardware.toTelemetryJson())
        }
    }

    private fun connectToServer() {
        val endpoint = endpointInput.text.toString().trim()
        if (!endpoint.startsWith("wss://", ignoreCase = true)) {
            appendMessage("Система", "Для защиты соединения используется только wss://. Настройте TLS на сервере.", false)
            return
        }
        getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(ENDPOINT_KEY, endpoint).apply()
        socket.connect(endpoint)
    }

    private fun sendMessage() {
        val text = messageInput.text.toString().trim()
        if (text.isEmpty()) return
        appendMessage("Вы", text, false)
        val payload = JSONObject()
            .put("type", "chat.message")
            .put("text", text)
            .put("conversation_id", "android")
        if (socket.send(payload.toString())) {
            messageInput.text.clear()
        } else {
            appendMessage("Система", "Нет соединения. Сообщение не отправлено; подключитесь к серверу и повторите.", false)
        }
    }

    private fun appendMessage(author: String, text: String, assistant: Boolean) {
        val item = TextView(this).apply {
            this.text = "$author\n$text"
            textSize = 15f
            setTextColor(0xFF17243A.toInt())
            setPadding(12, 10, 12, 10)
            setBackgroundColor(if (assistant) 0xFFE7EEF8.toInt() else 0xFFF2F3F5.toInt())
        }
        val params = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        ).apply { bottomMargin = 10 }
        transcript.addView(item, params)
        if (assistant && ttsReady) tts.speak(text, TextToSpeech.QUEUE_FLUSH, null, "automindai_reply")
    }

    private fun startSpeechInput() {
        if (!SpeechRecognizer.isRecognitionAvailable(this)) {
            appendMessage("Система", "На устройстве нет доступного сервиса распознавания речи.", false)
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
        try {
            startActivityForResult(intent, SPEECH_REQUEST)
        } catch (_: Exception) {
            appendMessage("Система", "Не удалось запустить распознавание речи.", false)
        }
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == AUDIO_PERMISSION_REQUEST && grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {
            startSpeechInput()
        }
    }

    @Deprecated("Deprecated Android callback retained for API 26 compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == SPEECH_REQUEST && resultCode == RESULT_OK) {
            val recognized = data?.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS)?.firstOrNull()
            if (!recognized.isNullOrBlank()) {
                messageInput.setText(recognized)
                sendMessage()
            }
        }
    }

    override fun onInit(status: Int) {
        ttsReady = status == TextToSpeech.SUCCESS
        if (ttsReady) tts.language = Locale("ru", "RU")
    }

    private fun matchWrap() = LinearLayout.LayoutParams(
        LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
    )
    private fun weightWrap() = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)

    override fun onDestroy() {
        socket.disconnect()
        if (::tts.isInitialized) tts.shutdown()
        super.onDestroy()
    }
}

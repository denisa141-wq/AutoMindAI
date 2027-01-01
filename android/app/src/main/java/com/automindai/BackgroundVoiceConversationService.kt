package com.automindai

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.speech.RecognitionListener
import android.speech.RecognizerIntent
import android.speech.SpeechRecognizer
import android.speech.tts.TextToSpeech
import android.speech.tts.UtteranceProgressListener
import android.content.pm.PackageManager.PERMISSION_GRANTED
import com.automindai.ai.ConversationHistoryStore
import com.automindai.ai.ConversationPrompt
import com.automindai.ai.ConversationTurn
import com.automindai.ai.EncryptedAiSettings
import com.automindai.ai.FailoverChatClient
import com.automindai.ai.OpenAiChatEndpointPolicy
import com.automindai.speech.Qwen3TtsPlayback
import com.automindai.speech.SpeechEngineGateway
import java.util.Locale
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException

/**
 * User-started microphone foreground service for voice conversations that must
 * continue after MainActivity leaves the foreground. Start it only while the
 * Activity is visible and RECORD_AUDIO (and notification permission on API 33+)
 * have been granted.
 *
 * The service owns recognition and playback. It intentionally uses configured
 * cloud or OpenAI-compatible local endpoints; the embedded llama.cpp runtime
 * remains owned by MainActivity and is not opened a second time here.
 */
class BackgroundVoiceConversationService : Service() {
    private val main = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor { task ->
        Thread(task, "AutoMindAI-BackgroundVoice").apply { isDaemon = true }
    }
    private lateinit var settings: EncryptedAiSettings
    private lateinit var history: ConversationHistoryStore
    private lateinit var qwenTts: Qwen3TtsPlayback
    private var recognizer: SpeechRecognizer? = null
    private var androidTts: TextToSpeech? = null
    private var androidTtsReady = false
    private var androidTtsInitializationComplete = false
    private var pendingSpeech: String? = null
    @Volatile private var active = false
    @Volatile private var awaitingReply = false
    private var recognitionFailures = 0

    private val restartRecognition = Runnable { startRecognition() }

    override fun onCreate() {
        super.onCreate()
        settings = EncryptedAiSettings(applicationContext)
        history = ConversationHistoryStore(applicationContext)
        qwenTts = Qwen3TtsPlayback(applicationContext)
        createNotificationChannel()
        initializeAndroidTts()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> {
                stopSession()
                stopSelf(startId)
                return START_NOT_STICKY
            }
            ACTION_START -> Unit
            else -> {
                stopSelf(startId)
                return START_NOT_STICKY
            }
        }

        if (active) return START_NOT_STICKY
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PERMISSION_GRANTED) {
            saveStatus("Для фонового голоса требуется разрешение на микрофон.")
            stopSelf(startId)
            return START_NOT_STICKY
        }
        if (Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PERMISSION_GRANTED) {
            saveStatus("Для фонового голоса требуется разрешение на уведомления с кнопкой остановки.")
            stopSelf(startId)
            return START_NOT_STICKY
        }
        try {
            startForegroundWithMicrophoneType(buildNotification("Проверяю распознавание речи и подключения…"))
        } catch (error: SecurityException) {
            saveStatus("Android запретил запуск фонового микрофона: ${error.message ?: "проверьте разрешения"}")
            stopSelf(startId)
            return START_NOT_STICKY
        } catch (error: RuntimeException) {
            saveStatus("Не удалось запустить foreground service: ${error.message ?: error.javaClass.simpleName}")
            stopSelf(startId)
            return START_NOT_STICKY
        }

        if (!SpeechRecognizer.isRecognitionAvailable(this)) {
            rejectStart(startId, "Системный сервис распознавания речи Android недоступен.")
            return START_NOT_STICKY
        }

        val cloudUrl = runCatching { settings.readChatBaseUrl() }.getOrDefault("")
        val cloudModel = runCatching { settings.readChatModel() }.getOrDefault("")
        val cloudKey = runCatching { settings.readApiKey() }.getOrDefault("")
        val localUrl = runCatching { settings.readLocalChatBaseUrl() }.getOrDefault("")
        val localModel = runCatching { settings.readLocalChatModel() }.getOrDefault("")
        if (!BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl, cloudModel, cloudKey, localUrl, localModel
            )) {
            rejectStart(
                startId,
                "Фоновый голос требует настроенного облачного API или локального OpenAI-совместимого сервера. " +
                    "Встроенная GGUF-модель пока работает в основном экране."
            )
            return START_NOT_STICKY
        }

        active = true
        runningInstance = true
        saveStatus("Фоновый голосовой режим запущен.")
        getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE).edit()
            .putBoolean(KEY_ACTIVE, true)
            .apply()
        initializeRecognizer()
        updateNotification("Слушаю. Чтобы остановить, нажмите кнопку в уведомлении.")
        main.post(restartRecognition)
        return START_NOT_STICKY
    }

    private fun rejectStart(startId: Int, status: String) {
        saveStatus(status)
        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf(startId)
    }

    private fun startForegroundWithMicrophoneType(notification: Notification) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(
                NOTIFICATION_ID,
                notification,
                ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE
            )
        } else {
            startForeground(NOTIFICATION_ID, notification)
        }
    }

    private fun initializeRecognizer() {
        runCatching {
            recognizer?.let { runCatching { it.cancel() }; runCatching { it.destroy() } }
            recognizer = SpeechRecognizer.createSpeechRecognizer(applicationContext).also {
                it.setRecognitionListener(recognitionListener)
            }
        }.onFailure {
            saveStatus("Не удалось создать системный распознаватель речи: ${it.message}")
            stopSession()
            stopSelf()
        }
    }

    private val recognitionListener = object : RecognitionListener {
        override fun onReadyForSpeech(params: android.os.Bundle?) {
            if (active) updateNotification("Слушаю. Голосовой режим продолжится при сворачивании приложения.")
        }
        override fun onBeginningOfSpeech() = Unit
        override fun onRmsChanged(rmsdB: Float) = Unit
        override fun onBufferReceived(buffer: ByteArray?) = Unit
        override fun onEndOfSpeech() = Unit
        override fun onPartialResults(partialResults: android.os.Bundle?) = Unit
        override fun onEvent(eventType: Int, params: android.os.Bundle?) = Unit

        override fun onError(error: Int) {
            if (!active || awaitingReply) return
            if (error == SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS) {
                saveStatus("Android отозвал разрешение на микрофон. Голосовой режим остановлен.")
                stopSession()
                stopSelf()
                return
            }
            if (error == SpeechRecognizer.ERROR_NO_MATCH ||
                error == SpeechRecognizer.ERROR_SPEECH_TIMEOUT) {
                scheduleRecognitionRestart(350L)
                return
            }
            recognitionFailures += 1
            if (recognitionFailures >= MAX_RECOGNITION_FAILURES) {
                saveStatus("Системный распознаватель многократно завершался с ошибкой. Голосовой режим остановлен.")
                stopSession()
                stopSelf()
                return
            }
            scheduleRecognitionRestart(
                if (error == SpeechRecognizer.ERROR_RECOGNIZER_BUSY) 1_200L else 700L
            )
        }

        override fun onResults(results: android.os.Bundle?) {
            if (!active || awaitingReply) return
            val recognized = results
                ?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                ?.firstOrNull()
                ?.trim()
                .orEmpty()
            if (recognized.isBlank()) {
                scheduleRecognitionRestart(350L)
                return
            }
            recognitionFailures = 0
            awaitingReply = true
            main.removeCallbacks(restartRecognition)
            updateNotification("Распознано. Формирую ответ…")
            processTurn(recognized.take(ConversationPrompt.MAX_CURRENT_TEXT_CHARS))
        }
    }

    private fun initializeAndroidTts() {
        runCatching {
            androidTts = TextToSpeech(applicationContext) { status ->
                main.post {
                    androidTtsInitializationComplete = true
                    val engine = androidTts ?: run {
                        pendingSpeech = null
                        finishPlayback()
                        return@post
                    }
                    androidTtsReady = status == TextToSpeech.SUCCESS
                    if (androidTtsReady) {
                        val language = engine.setLanguage(
                            Locale.Builder().setLanguage("ru").setRegion("RU").build()
                        )
                        androidTtsReady = language != TextToSpeech.LANG_MISSING_DATA &&
                            language != TextToSpeech.LANG_NOT_SUPPORTED
                    }
                    engine.setOnUtteranceProgressListener(object : UtteranceProgressListener() {
                        override fun onStart(utteranceId: String?) = Unit
                        override fun onDone(utteranceId: String?) {
                            main.post { finishPlayback() }
                        }
                        override fun onError(utteranceId: String?) {
                            main.post { finishPlayback() }
                        }
                    })
                    if (androidTtsReady) {
                        pendingSpeech?.let {
                            pendingSpeech = null
                            speakWithAndroidTts(it)
                        }
                    } else if (pendingSpeech != null) {
                        pendingSpeech = null
                        updateNotification("Русский Android TTS недоступен; продолжаю прослушивание.")
                        finishPlayback()
                    }
                }
            }
        }.onFailure {
            androidTtsInitializationComplete = true
            androidTtsReady = false
            pendingSpeech = null
            finishPlayback()
        }
    }

    private fun processTurn(userText: String) {
        try {
            worker.execute {
                val result = runCatching {
                    val context = runCatching { history.recentTurns(ConversationPrompt.MAX_HISTORY_TURNS) }
                        .getOrDefault(emptyList())
                    val prompt = ConversationPrompt.compose(context, userText)
                    val key = runCatching { settings.readApiKey() }.getOrDefault("")
                    FailoverChatClient(
                        cloudBaseUrl = settings.readChatBaseUrl(),
                        cloudModel = settings.readChatModel(),
                        cloudApiKey = key,
                        localBaseUrl = settings.readLocalChatBaseUrl(),
                        localModel = settings.readLocalChatModel()
                    ).reply(prompt)
                }
                result.onSuccess { reply ->
                    runCatching { history.append(ConversationTurn(userText, reply.text)) }
                }
                main.post {
                    if (!active) return@post
                    result.fold(
                        { reply ->
                            updateNotification("Ответ готов. Воспроизвожу голос…")
                            speak(reply.text)
                        },
                        { error ->
                            updateNotification("Ошибка ИИ. Слушаю следующую фразу.")
                            saveStatus(error.message ?: "Не удалось получить ответ ИИ.")
                            finishPlayback()
                        }
                    )
                }
            }
        } catch (_: RejectedExecutionException) {
            updateNotification("Очередь ИИ занята. Повторите фразу.")
            finishPlayback()
        }
    }

    private fun speak(text: String) {
        if (!active || text.isBlank()) {
            finishPlayback()
            return
        }
        val endpoint = runCatching { settings.readSpeechGatewayUrl() }.getOrDefault("")
        val token = runCatching { settings.readSpeechGatewayToken() }.getOrDefault("")
        if (SpeechEngineGateway.validateBaseUrl(endpoint) == null && token.isNotBlank()) {
            qwenTts.speak(
                text = text.take(SpeechEngineGateway.MAX_TEXT_CHARS),
                baseUrl = endpoint,
                token = token,
                onStarted = { updateNotification("Воспроизвожу ответ Qwen3-TTS…") },
                onFinished = { finishPlayback() },
                onFailure = { speakWithAndroidTts(text) }
            )
        } else {
            speakWithAndroidTts(text)
        }
    }

    private fun speakWithAndroidTts(text: String) {
        if (!active) return
        val engine = androidTts
        if (!androidTtsInitializationComplete) {
            pendingSpeech = text.take(8_000)
            updateNotification("Ответ получен; ожидаю готовности русского Android TTS.")
            return
        }
        if (!androidTtsReady || engine == null) {
            pendingSpeech = null
            saveStatus("Русский Android TTS недоступен; ответ не был озвучен.")
            updateNotification("Русский Android TTS недоступен; продолжаю прослушивание.")
            finishPlayback()
            return
        }
        val result = runCatching {
            engine.speak(
                text.take(8_000),
                TextToSpeech.QUEUE_FLUSH,
                null,
                TTS_UTTERANCE_ID
            )
        }.getOrDefault(TextToSpeech.ERROR)
        if (result == TextToSpeech.ERROR) {
            saveStatus("Android TextToSpeech не смог воспроизвести ответ.")
            finishPlayback()
        } else {
            updateNotification("Воспроизвожу ответ Android TTS…")
        }
    }

    private fun finishPlayback() {
        if (!active) return
        awaitingReply = false
        updateNotification("Слушаю. Фоновый голосовой режим активен.")
        scheduleRecognitionRestart(650L)
    }

    private fun startRecognition() {
        if (!active || awaitingReply) return
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PERMISSION_GRANTED) {
            saveStatus("Разрешение на микрофон отозвано. Голосовой режим остановлен.")
            stopSession()
            stopSelf()
            return
        }
        val speechRecognizer = recognizer
        if (speechRecognizer == null) {
            initializeRecognizer()
            return
        }
        val request = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
            putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
            putExtra(RecognizerIntent.EXTRA_LANGUAGE, "ru-RU")
            putExtra(RecognizerIntent.EXTRA_LANGUAGE_PREFERENCE, "ru-RU")
            putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1)
            putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, false)
            putExtra(RecognizerIntent.EXTRA_PROMPT, "Говорите")
        }
        runCatching { speechRecognizer.startListening(request) }
            .onFailure { scheduleRecognitionRestart(1_000L) }
    }

    private fun scheduleRecognitionRestart(delayMs: Long) {
        if (!active || awaitingReply) return
        main.removeCallbacks(restartRecognition)
        main.postDelayed(restartRecognition, delayMs.coerceIn(150L, 5_000L))
    }

    private fun stopSession() {
        if (!active) return
        active = false
        runningInstance = false
        awaitingReply = false
        main.removeCallbacks(restartRecognition)
        recognizer?.let {
            runCatching { it.cancel() }
            runCatching { it.destroy() }
        }
        recognizer = null
        qwenTts.stop()
        runCatching { androidTts?.stop() }
        pendingSpeech = null
        getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE).edit()
            .putBoolean(KEY_ACTIVE, false)
            .apply()
        stopForeground(STOP_FOREGROUND_REMOVE)
    }

    private fun createNotificationChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return
        val manager = getSystemService(NotificationManager::class.java) ?: return
        manager.createNotificationChannel(
            NotificationChannel(
                CHANNEL_ID,
                "Фоновый голос AutoMindAI",
                NotificationManager.IMPORTANCE_LOW
            ).apply {
                description = "Постоянное уведомление активного голосового режима с кнопкой остановки."
                setShowBadge(false)
            }
        )
    }

    private fun buildNotification(status: String): Notification {
        val openApp = PendingIntent.getActivity(
            this,
            REQUEST_OPEN_APP,
            Intent(this, MainActivity::class.java).apply {
                flags = Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP
            },
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        val stopService = PendingIntent.getService(
            this,
            REQUEST_STOP_SERVICE,
            Intent(this, BackgroundVoiceConversationService::class.java).setAction(ACTION_STOP),
            PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE
        )
        return Notification.Builder(this, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_btn_speak_now)
            .setContentTitle("AutoMindAI — фоновый голос")
            .setContentText(status)
            .setCategory(Notification.CATEGORY_SERVICE)
            .setContentIntent(openApp)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .addAction(
                Notification.Action.Builder(
                    android.graphics.drawable.Icon.createWithResource(this, android.R.drawable.ic_media_pause),
                    "Остановить",
                    stopService
                ).build()
            )
            .build()
    }

    private fun updateNotification(status: String) {
        if (!active) return
        getSystemService(NotificationManager::class.java)
            ?.notify(NOTIFICATION_ID, buildNotification(status))
    }

    private fun saveStatus(status: String) {
        getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE).edit()
            .putString(KEY_LAST_STATUS, status.take(400))
            .apply()
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onDestroy() {
        stopSession()
        worker.shutdownNow()
        runCatching { recognizer?.destroy() }
        recognizer = null
        runCatching { qwenTts.close() }
        runCatching { history.close() }
        runCatching { androidTts?.shutdown() }
        androidTts = null
        super.onDestroy()
    }

    companion object {
        const val ACTION_START = "com.automindai.action.BACKGROUND_VOICE_START"
        const val ACTION_STOP = "com.automindai.action.BACKGROUND_VOICE_STOP"
        const val PREFERENCES = "background_voice_state"
        const val KEY_ACTIVE = "active"
        const val KEY_LAST_STATUS = "last_status"

        private const val CHANNEL_ID = "automindai_background_voice"
        private const val NOTIFICATION_ID = 8401
        private const val REQUEST_OPEN_APP = 8402
        private const val REQUEST_STOP_SERVICE = 8403
        private const val TTS_UTTERANCE_ID = "automindai_background_voice_response"
        private const val MAX_RECOGNITION_FAILURES = 8
        @Volatile private var runningInstance = false

        fun isRunning(context: Context): Boolean =
            runningInstance && context.getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE)
                .getBoolean(KEY_ACTIVE, false)

        fun lastStatus(context: Context): String =
            context.getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE)
                .getString(KEY_LAST_STATUS, "").orEmpty()
    }
}

/** A background session needs a provider that remains available after Activity stops. */
internal object BackgroundVoiceProviderPolicy {
    fun hasConfiguredProvider(
        cloudUrl: String,
        cloudModel: String,
        cloudApiKey: String,
        localUrl: String,
        localModel: String
    ): Boolean {
        val cloudReady = cloudUrl.isNotBlank() &&
            cloudModel.isNotBlank() &&
            cloudApiKey.isNotBlank() &&
            OpenAiChatEndpointPolicy.validateCloudBaseUrl(cloudUrl) == null
        val localReady = localUrl.isNotBlank() &&
            localModel.isNotBlank() &&
            OpenAiChatEndpointPolicy.validateLocalBaseUrl(localUrl) == null
        return cloudReady || localReady
    }
}

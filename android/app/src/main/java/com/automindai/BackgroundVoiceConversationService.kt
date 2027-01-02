package com.automindai

import androidx.core.content.edit
import android.Manifest
import android.annotation.SuppressLint
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import java.io.ByteArrayOutputStream
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.ResultReceiver
import android.speech.RecognitionListener
import android.speech.RecognizerIntent
import android.speech.SpeechRecognizer
import android.speech.tts.TextToSpeech
import android.speech.tts.UtteranceProgressListener
import android.content.pm.PackageManager.PERMISSION_GRANTED
import com.automindai.ai.ConversationPrompt
import com.automindai.ai.ConversationTurn
import com.automindai.ai.ChatReply
import com.automindai.ai.EncryptedAiSettings
import com.automindai.ai.FailoverChatClient
import com.automindai.ai.OpenAiChatEndpointPolicy
import com.automindai.speech.Qwen3TtsPlayback
import com.automindai.speech.SpeechEngineGateway
import java.util.Locale
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import kotlin.math.sqrt

/**
 * User-started microphone foreground service for voice conversations that must
 * continue after MainActivity leaves the foreground. Start it only while the
 * Activity is visible and RECORD_AUDIO (and notification permission on API 33+)
 * have been granted.
 *
 * The service owns recognition and playback. It shares the application-scoped
 * llama.cpp runtime with MainActivity, so local-first replies continue after
 * the Activity leaves the foreground. Configured endpoints remain optional fallback.
 */
class BackgroundVoiceConversationService : Service() {
    private val main = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor { task ->
        Thread(task, "AutoMindAI-BackgroundVoice").apply { isDaemon = true }
    }
    private val gatewayRecorder = AndroidPcmAudioRecorder()
    private lateinit var settings: EncryptedAiSettings
    private lateinit var qwenTts: Qwen3TtsPlayback
    private var recognizer: SpeechRecognizer? = null
    private var androidTts: TextToSpeech? = null
    private var androidTtsReady = false
    private var androidTtsInitializationComplete = false
    private var pendingSpeech: String? = null
    @Volatile private var active = false
    @Volatile private var awaitingReply = false
    @Volatile private var gatewayCaptureActive = false
    private var recognitionFailures = 0
    private var gatewayFailureCount = 0
    private var forceGatewayStt = false
    private var recognizerListening = false
    @Volatile private var stopPending = false
    @Volatile private var serviceDestroying = false
    private var stopBarrier: MicrophoneReleaseBarrier? = null
    private val stopCompletionCallbacks = mutableListOf<(Boolean) -> Unit>()

    private val recognizerReleaseTimeout = Runnable {
        val barrier = stopBarrier
        if (!stopPending || barrier == null || barrier.isSpeechRecognizerReleased()) return@Runnable
        runCatching { recognizer?.destroy() }
        recognizer = null
        recognizerListening = false
        barrier.markSpeechRecognizerReleaseUnconfirmed()
        saveStatus("Android SpeechRecognizer не подтвердил освобождение микрофона; новый захват заблокирован.")
        completeStopIfReady()
    }

    private val restartRecognition = Runnable { startRecognition() }

    override fun onCreate() {
        super.onCreate()
        settings = EncryptedAiSettings(applicationContext)
        qwenTts = Qwen3TtsPlayback(applicationContext)
        createNotificationChannel()
        initializeAndroidTts()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_STOP -> {
                val receiver = stopResultReceiver(intent)
                stopSession { released ->
                    val resultCode = if (released) RESULT_MICROPHONE_RELEASED
                        else RESULT_MICROPHONE_RELEASE_FAILED
                    runCatching { receiver?.send(resultCode, Bundle()) }
                    stopSelfResult(startId)
                }
                return START_NOT_STICKY
            }
            ACTION_START -> {
                if (ProcessMicrophoneReleaseGate.isBlocked()) {
                    saveStatus("Предыдущая остановка не подтвердила освобождение микрофона. Перезапустите AutoMindAI перед новым сеансом.")
                    stopSelf(startId)
                    return START_NOT_STICKY
                }
                if (stopPending) {
                    saveStatus("Завершаю предыдущий микрофонный сеанс. Повторите запуск после остановки.")
                    stopCompletionCallbacks += { _ -> stopSelfResult(startId) }
                    return START_NOT_STICKY
                }
            }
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

        val systemSpeechAvailable = LocalSpeechRecognition.isAvailable(this)
        forceGatewayStt = false
        if (!systemSpeechAvailable) {
            rejectStart(
                startId,
                "Локальное распознавание речи недоступно. Нужен Android 12+ и установленный офлайн-пакет русского языка. Сетевой Speech Gateway не запускается."
            )
            return START_NOT_STICKY
        }

        val cloudUrl = runCatching { settings.readChatBaseUrl() }.getOrDefault("")
        val cloudModel = runCatching { settings.readChatModel() }.getOrDefault("")
        val cloudKey = runCatching { settings.readApiKey() }.getOrDefault("")
        val localUrl = runCatching { settings.readLocalChatBaseUrl() }.getOrDefault("")
        val localModel = runCatching { settings.readLocalChatModel() }.getOrDefault("")
        val chatGatewayUrl = runCatching { settings.readChatGatewayUrl() }.getOrDefault("")
        val chatGatewayToken = runCatching { settings.readChatGatewayToken() }.getOrDefault("")
        val app = application as AutoMindAIApplication
        val embeddedLocalAvailable = app.embeddedLocalModelManager.isLocalInferenceAvailable()
        if (!BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudUrl, cloudModel, cloudKey, localUrl, localModel, chatGatewayUrl, chatGatewayToken,
                embeddedLocalModelAvailable = embeddedLocalAvailable
            )) {
            rejectStart(
                startId,
                "Фоновый голос требует доступной локальной GGUF-модели или настроенного дополнительного Chat Gateway/API."
            )
            return START_NOT_STICKY
        }

        active = true
        runningInstance = true
        saveStatus("Фоновый голосовой режим запущен.")
        getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE).edit { putBoolean(KEY_ACTIVE, true) }
        if (systemSpeechAvailable) initializeRecognizer() else recognizer = null
        updateNotification(
            if (systemSpeechAvailable) "Слушаю через Android SpeechRecognizer."
            else "Слушаю через Faster-Whisper Speech Gateway."
        )
        main.post(restartRecognition)
        return START_NOT_STICKY
    }

    private fun rejectStart(startId: Int, status: String) {
        saveStatus(status)
        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf(startId)
    }

    @SuppressLint("InlinedApi")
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
            recognizer = (LocalSpeechRecognition.create(applicationContext)
                ?: error("Локальный распознаватель речи недоступен")).also {
                it.setRecognitionListener(recognitionListener)
            }
            recognizerListening = false
            forceGatewayStt = false
            recognitionFailures = 0
        }.onFailure {
            recognizer = null
            saveStatus("Не удалось создать локальный распознаватель речи: ${it.message}")
            stopSession { _ -> stopSelf() }
        }
    }

    private val recognitionListener = object : RecognitionListener {
        override fun onReadyForSpeech(params: android.os.Bundle?) {
            if (active) updateNotification("Слушаю. Голосовой режим продолжится при сворачивании приложения.")
        }
        override fun onBeginningOfSpeech() = Unit
        override fun onRmsChanged(rmsdB: Float) = Unit
        override fun onBufferReceived(buffer: ByteArray?) = Unit
        override fun onEndOfSpeech() {
            // Input capture has ended; Android may still decode results, but no
            // active recognition recording should retain microphone ownership.
            recognizerListening = false
        }
        override fun onPartialResults(partialResults: android.os.Bundle?) = Unit
        override fun onEvent(eventType: Int, params: android.os.Bundle?) = Unit

        override fun onError(error: Int) {
            recognizerListening = false
            if (stopPending) {
                acknowledgeSpeechRecognizerStopped()
                return
            }
            if (!active || awaitingReply) return
            if (error == SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS) {
                saveStatus("Android отозвал разрешение на микрофон. Голосовой режим остановлен.")
                stopSession { stopSelf() }
                return
            }
            if (error == SpeechRecognizer.ERROR_NO_MATCH ||
                error == SpeechRecognizer.ERROR_SPEECH_TIMEOUT) {
                scheduleRecognitionRestart(350L)
                return
            }
            if (error == SpeechRecognizer.ERROR_LANGUAGE_NOT_SUPPORTED ||
                error == SpeechRecognizer.ERROR_LANGUAGE_UNAVAILABLE) {
                saveStatus("Офлайн-пакет русского языка недоступен. Установите его в настройках распознавания Android.")
                stopSession { _ -> stopSelf() }
                return
            }
            recognitionFailures += 1
            if (recognitionFailures >= MAX_RECOGNITION_FAILURES) {
                saveStatus("Системный распознаватель многократно завершался с ошибкой. Голосовой режим остановлен.")
                stopSession { stopSelf() }
                return
            }
            scheduleRecognitionRestart(
                if (error == SpeechRecognizer.ERROR_RECOGNIZER_BUSY) 1_200L else 700L
            )
        }

        override fun onResults(results: android.os.Bundle?) {
            recognizerListening = false
            if (stopPending) {
                acknowledgeSpeechRecognizerStopped()
                return
            }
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

    private fun buildLocalMemoryContext(app: AutoMindAIApplication, query: String): String {
        val notes = runCatching {
            val terms = query.lowercase(Locale.ROOT)
                .split(Regex("[^\\p{L}\\p{N}]+"))
                .filter { it.length >= 3 }
                .distinct()
                .take(6)
            if (terms.isEmpty()) app.knowledgeNoteStore.search(query).take(5)
            else terms.flatMap { app.knowledgeNoteStore.search(it).take(3) }
                .distinctBy { it.id }
                .take(5)
        }.getOrDefault(emptyList())
        return notes.map { "[Локальная заметка] ${it.title}: ${it.body.take(1_200)}" }
            .distinct().take(8).joinToString("\n").take(8_000)
    }

    private fun processTurn(userText: String) {
        try {
            worker.execute {
                val result = runCatching {
                    val app = application as AutoMindAIApplication
                    val history = settings.readConversationHistory()
                    val conversation = ConversationPrompt.compose(history, userText)
                    val memoryContext = buildLocalMemoryContext(app, userText)
                    val prompt = if (memoryContext.isBlank()) conversation else
                        "Релевантные заметки из локальной памяти AutoMindAI:\n" +
                            memoryContext + "\n\n" + conversation
                    val localAnswer = app.embeddedLocalModelManager.generateOrNull(prompt)
                    if (!localAnswer.isNullOrBlank()) {
                        ChatReply(localAnswer, "Локальная Qwen3 0.6B · устройство")
                    } else {
                        val key = runCatching { settings.readApiKey() }.getOrDefault("")
                        val cloudBaseUrl = settings.readChatBaseUrl()
                        val cloudModel = settings.readChatModel()
                        val localBaseUrl = settings.readLocalChatBaseUrl()
                        val localModel = settings.readLocalChatModel()
                        val gatewayBaseUrl = settings.readChatGatewayUrl()
                        val gatewayToken = settings.readChatGatewayToken()
                        if (!BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                                cloudBaseUrl, cloudModel, key, localBaseUrl, localModel,
                                gatewayBaseUrl, gatewayToken
                            )) {
                            throw IllegalStateException(
                                "Локальная GGUF-модель не выполнила запрос. Проверьте установку Qwen3 " +
                                    "и доступную память устройства."
                            )
                        }
                        FailoverChatClient(
                            cloudBaseUrl = cloudBaseUrl,
                            cloudModel = cloudModel,
                            cloudApiKey = key,
                            localBaseUrl = localBaseUrl,
                            localModel = localModel,
                            chatGatewayBaseUrl = gatewayBaseUrl,
                            chatGatewayToken = gatewayToken
                        ).reply(prompt)
                    }
                }
                result.onSuccess { reply ->
                    runCatching {
                        settings.saveConversationHistory(
                            (settings.readConversationHistory() + ConversationTurn(userText, reply.text))
                                .takeLast(ConversationPrompt.MAX_HISTORY_TURNS)
                        )
                    }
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
                onFailure = { error ->
                    val failureStatus = getString(R.string.qwen3_tts_unavailable, error.take(240))
                    saveStatus(failureStatus)
                    updateNotification(failureStatus)
                    speakWithAndroidTts(text)
                },
                // The background service has no attached avatar renderer; keep PCM
                // amplitude callbacks local to the foreground Activity renderer.
                onAmplitudeAvailability = { _ -> },
                onAmplitude = { _ -> }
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
            stopSession { stopSelf() }
            return
        }
        val speechRecognizer = recognizer
        if (speechRecognizer == null) {
            if (LocalSpeechRecognition.isAvailable(this)) initializeRecognizer()
            else {
                saveStatus("Локальное распознавание речи недоступно; сетевой fallback отключён.")
                stopSession { _ -> stopSelf() }
            }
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
        runCatching {
            recognizerListening = true
            speechRecognizer.startListening(request)
        }.onFailure {
            recognizerListening = false
            scheduleRecognitionRestart(1_000L)
        }
    }

    private fun speechGatewayConfig(): Pair<String, String>? {
        val endpoint = runCatching { settings.readSpeechGatewayUrl() }.getOrDefault("")
        val token = runCatching { settings.readSpeechGatewayToken() }.getOrDefault("")
        if (token.isBlank() || SpeechEngineGateway.validateBaseUrl(endpoint) != null) return null
        return endpoint to token
    }

    /**
     * Fallback STT path for devices without a working Android SpeechRecognizer.
     * PCM16LE is held in memory only and sent over HTTPS after speech plus a
     * bounded silence interval, or at the recorder's 30-second hard limit.
     */
    private fun startGatewayCapture() {
        if (!active || awaitingReply || gatewayCaptureActive) return
        val (endpoint, token) = speechGatewayConfig() ?: run {
            saveStatus("Faster-Whisper URL/token не настроены.")
            updateNotification("Нет доступного сервиса распознавания речи.")
            stopSession { stopSelf() }
            return
        }

        val audio = ByteArrayOutputStream(AndroidPcmAudioRecorder.MAX_AUDIO_BYTES)
        var speechDetected = false
        var trailingSilenceBytes = 0
        gatewayCaptureActive = true
        val started = gatewayRecorder.start(
            onChunk = { chunk ->
                audio.write(chunk)
                val rms = pcmRms(chunk)
                if (rms >= SPEECH_RMS_THRESHOLD) {
                    speechDetected = true
                    trailingSilenceBytes = 0
                } else if (speechDetected) {
                    trailingSilenceBytes += chunk.size
                    if (trailingSilenceBytes >= TRAILING_SILENCE_BYTES) {
                        gatewayRecorder.stop()
                    }
                }
            },
            onComplete = { totalBytes ->
                gatewayCaptureActive = false
                val pcm = audio.toByteArray()
                if (!active) {
                    pcm.fill(0)
                    return@start
                }
                if (totalBytes <= 0 || pcm.isEmpty() || !speechDetected) {
                    pcm.fill(0)
                    updateNotification("Речь не обнаружена. Продолжаю слушать.")
                    scheduleRecognitionRestart(350L)
                    return@start
                }
                updateNotification("Аудио записано. Распознаю речь через Faster-Whisper…")
                try {
                    worker.execute {
                        val transcript = runCatching {
                            SpeechEngineGateway(endpoint, token).use { it.transcribePcm16(pcm) }
                        }
                        pcm.fill(0)
                        main.post {
                            if (!active) return@post
                            transcript.fold(
                                { text ->
                                    recognitionFailures = 0
                                    gatewayFailureCount = 0
                                    awaitingReply = true
                                    updateNotification("Речь распознана. Формирую ответ…")
                                    processTurn(text.take(ConversationPrompt.MAX_CURRENT_TEXT_CHARS))
                                },
                                { error ->
                                    gatewayFailureCount += 1
                                    saveStatus("Faster-Whisper: ${error.message ?: error.javaClass.simpleName}")
                                    if (gatewayFailureCount >= MAX_GATEWAY_FAILURES) {
                                        saveStatus("Faster-Whisper завершился с ошибками $gatewayFailureCount раз. Фоновый режим остановлен.")
                                        stopSession { stopSelf() }
                                    } else {
                                        updateNotification("Ошибка Faster-Whisper ($gatewayFailureCount/$MAX_GATEWAY_FAILURES). Повторяю…")
                                        scheduleRecognitionRestart(700L)
                                    }
                                }
                            )
                        }
                    }
                } catch (_: RejectedExecutionException) {
                    pcm.fill(0)
                    updateNotification("Очередь распознавания занята. Продолжаю слушать.")
                    scheduleRecognitionRestart(700L)
                }
            },
            onCancelled = {
                gatewayCaptureActive = false
                if (active) scheduleRecognitionRestart(500L)
            },
            onError = { error ->
                gatewayCaptureActive = false
                if (active) {
                    gatewayFailureCount += 1
                    saveStatus("Faster-Whisper запись: ${error.take(240)}")
                    if (gatewayFailureCount >= MAX_GATEWAY_FAILURES) {
                        saveStatus("Ошибка микрофона повторилась $gatewayFailureCount раз. Фоновый режим остановлен.")
                        stopSession { stopSelf() }
                    } else {
                        updateNotification("Ошибка микрофона ($gatewayFailureCount/$MAX_GATEWAY_FAILURES). Повторяю запуск…")
                        scheduleRecognitionRestart(1_000L)
                    }
                }
            }
        )
        if (!started) {
            gatewayCaptureActive = false
            gatewayFailureCount += 1
            if (gatewayFailureCount >= MAX_GATEWAY_FAILURES) {
                saveStatus("Не удалось запустить микрофон $gatewayFailureCount раз. Фоновый режим остановлен.")
                stopSession { stopSelf() }
            } else {
                updateNotification("Не удалось запустить PCM-запись ($gatewayFailureCount/$MAX_GATEWAY_FAILURES). Повторяю…")
                scheduleRecognitionRestart(1_000L)
            }
        } else {
            updateNotification("Слушаю через Faster-Whisper. Максимальная длительность фразы — 30 секунд.")
        }
    }

    private fun pcmRms(pcm: ByteArray): Int {
        var energy = 0L
        var samples = 0
        var index = 0
        while (index + 1 < pcm.size) {
            val value = (pcm[index].toInt() and 0xff) or (pcm[index + 1].toInt() shl 8)
            val sample = value.toShort().toInt()
            energy += sample.toLong() * sample.toLong()
            samples += 1
            index += 2
        }
        if (samples == 0) return 0
        return sqrt(energy.toDouble() / samples).toInt()
    }

    private fun scheduleRecognitionRestart(delayMs: Long) {
        if (!active || awaitingReply) return
        main.removeCallbacks(restartRecognition)
        main.postDelayed(restartRecognition, delayMs.coerceIn(150L, 5_000L))
    }

    @Suppress("DEPRECATION")
    private fun stopResultReceiver(intent: Intent?): ResultReceiver? {
        intent ?: return null
        return if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            intent.getParcelableExtra(EXTRA_STOP_RECEIVER, ResultReceiver::class.java)
        } else {
            intent.getParcelableExtra(EXTRA_STOP_RECEIVER) as? ResultReceiver
        }
    }

    /**
     * Stop all microphone clients before allowing another capture to start.
     * Android SpeechRecognizer has no synchronous release API: when actively
     * listening, wait for its cancellation callback. If it does not confirm
     * within a bounded timeout, fail closed and reject microphone handoff.
     */
    private fun stopSession(onStopped: (Boolean) -> Unit = { _ -> }) {
        if (stopPending) {
            stopCompletionCallbacks += onStopped
            return
        }
        if (!active && !runningInstance) {
            onStopped(true)
            return
        }

        stopPending = true
        ProcessMicrophoneReleaseGate.beginRelease()
        stopCompletionCallbacks += onStopped
        active = false
        awaitingReply = false
        main.removeCallbacks(restartRecognition)

        val waitForRecognizer = recognizer != null && recognizerListening
        val barrier = MicrophoneReleaseBarrier(
            expectsSpeechRecognizer = waitForRecognizer,
            expectsAudioRecord = gatewayRecorder.isRecording()
        )
        stopBarrier = barrier

        if (waitForRecognizer) {
            main.postDelayed(recognizerReleaseTimeout, RECOGNIZER_RELEASE_TIMEOUT_MS)
            runCatching { recognizer?.cancel() }.onFailure {
                runCatching { recognizer?.destroy() }
                recognizer = null
                recognizerListening = false
                barrier.markSpeechRecognizerReleaseUnconfirmed()
            }
        } else {
            runCatching { recognizer?.destroy() }
            recognizer = null
            recognizerListening = false
        }

        qwenTts.stop()
        runCatching { androidTts?.stop() }
        pendingSpeech = null

        gatewayRecorder.cancel {
            main.post {
                gatewayCaptureActive = false
                barrier.markAudioRecordReleased()
                completeStopIfReady()
            }
        }
    }

    /** Called only by the SpeechRecognizer cancellation/result callback. */
    private fun acknowledgeSpeechRecognizerStopped() {
        val barrier = stopBarrier ?: return
        if (!stopPending || barrier.isSpeechRecognizerReleased()) return
        main.removeCallbacks(recognizerReleaseTimeout)
        runCatching { recognizer?.destroy() }
        recognizer = null
        recognizerListening = false
        barrier.markSpeechRecognizerReleased()
        completeStopIfReady()
    }

    private fun completeStopIfReady() {
        val barrier = stopBarrier ?: return
        if (!stopPending || !barrier.isReady()) return

        main.removeCallbacks(recognizerReleaseTimeout)
        val microphoneReleaseConfirmed = barrier.isReleaseConfirmed()
        if (!microphoneReleaseConfirmed) {
            ProcessMicrophoneReleaseGate.block()
            saveStatus("Android SpeechRecognizer не подтвердил освобождение микрофона. Новый захват заблокирован до перезапуска приложения.")
        }
        runningInstance = false
        getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE).edit { putBoolean(KEY_ACTIVE, false) }
        if (!serviceDestroying) stopForeground(STOP_FOREGROUND_REMOVE)
        stopPending = false
        stopBarrier = null
        val callbacks = stopCompletionCallbacks.toList()
        stopCompletionCallbacks.clear()
        if (microphoneReleaseConfirmed) ProcessMicrophoneReleaseGate.confirmRelease()
        callbacks.forEach { callback -> runCatching { callback(microphoneReleaseConfirmed) } }
    }

    private fun createNotificationChannel() {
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
        getSharedPreferences(PREFERENCES, Context.MODE_PRIVATE).edit { putString(KEY_LAST_STATUS, status.take(400)) }
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onDestroy() {
        serviceDestroying = true
        stopSession()
        worker.shutdownNow()
        gatewayRecorder.close()
        runCatching { recognizer?.destroy() }
        recognizer = null
        runCatching { qwenTts.close() }
        runCatching { androidTts?.shutdown() }
        androidTts = null
        super.onDestroy()
    }

    companion object {
        const val ACTION_START = "com.automindai.action.BACKGROUND_VOICE_START"
        const val ACTION_STOP = "com.automindai.action.BACKGROUND_VOICE_STOP"
        const val EXTRA_STOP_RECEIVER = "com.automindai.extra.BACKGROUND_VOICE_STOP_RECEIVER"
        const val RESULT_MICROPHONE_RELEASED = 1
        const val RESULT_MICROPHONE_RELEASE_FAILED = 2
        const val PREFERENCES = "background_voice_state"
        const val KEY_ACTIVE = "active"
        const val KEY_LAST_STATUS = "last_status"

        private const val CHANNEL_ID = "automindai_background_voice"
        private const val NOTIFICATION_ID = 8401
        private const val REQUEST_OPEN_APP = 8402
        private const val REQUEST_STOP_SERVICE = 8403
        private const val TTS_UTTERANCE_ID = "automindai_background_voice_response"
        private const val MAX_RECOGNITION_FAILURES = 8
        private const val MAX_GATEWAY_FAILURES = 5
        private const val RECOGNIZER_RELEASE_TIMEOUT_MS = 2_500L
        private const val SPEECH_RMS_THRESHOLD = 500
        private const val TRAILING_SILENCE_BYTES = 48_000
        @Volatile private var runningInstance = false
        // Process-scoped fail-closed latch. It resets only when Android restarts
        // the application process, after the old microphone owner has exited.

        fun isMicrophoneReleaseBlocked(): Boolean = ProcessMicrophoneReleaseGate.isBlocked()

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
    fun hasSpeechInput(
        systemSpeechRecognizerAvailable: Boolean,
        speechGatewayUrl: String,
        speechGatewayToken: String
    ): Boolean {
        val gatewayReady = speechGatewayToken.isNotBlank() &&
            SpeechEngineGateway.validateBaseUrl(speechGatewayUrl) == null
        return systemSpeechRecognizerAvailable || gatewayReady
    }

    fun hasConfiguredProvider(
        cloudUrl: String,
        cloudModel: String,
        cloudApiKey: String,
        localUrl: String,
        localModel: String,
        chatGatewayUrl: String = "",
        chatGatewayToken: String = "",
        embeddedLocalModelAvailable: Boolean = false
    ): Boolean {
        val cloudReady = cloudUrl.isNotBlank() &&
            cloudModel.isNotBlank() &&
            cloudApiKey.isNotBlank() &&
            OpenAiChatEndpointPolicy.validateCloudBaseUrl(cloudUrl) == null
        val localReady = localUrl.isNotBlank() &&
            localModel.isNotBlank() &&
            OpenAiChatEndpointPolicy.validateLocalBaseUrl(localUrl) == null
        val chatGatewayReady = chatGatewayUrl.isNotBlank() &&
            chatGatewayToken.isNotBlank() &&
            OpenAiChatEndpointPolicy.validateGatewayBaseUrl(chatGatewayUrl) == null
        return embeddedLocalModelAvailable || cloudReady || localReady || chatGatewayReady
    }
}

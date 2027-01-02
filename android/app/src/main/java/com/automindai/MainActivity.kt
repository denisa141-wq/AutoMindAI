package com.automindai

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.ApplicationInfo
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ResultReceiver
import android.os.Bundle
import android.text.InputType
import android.speech.RecognizerIntent
import android.speech.RecognitionListener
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
import androidx.core.content.edit
import java.io.ByteArrayOutputStream
import java.io.File
import com.automindai.ai.EncryptedAiSettings
import com.automindai.DeviceFederationModule
import com.automindai.DeviceFederationRuntime
import com.automindai.ai.FailoverChatClient
import com.automindai.ai.ConversationPrompt
import com.automindai.ai.ConversationTurn
import com.automindai.ai.EmbeddedLocalModelManager
import com.automindai.ai.LocalLoraAdapterStore
import com.automindai.ai.QwenModelDownload
import com.automindai.ai.QwenDownloadPresentation
import com.automindai.ai.Qwen4ProviderProfile
import com.automindai.ai.OpenAiChatEndpointPolicy
import com.automindai.runtime.AndroidRuntimeMonitor
import com.automindai.speech.SpeechEngineGateway
import com.automindai.knowledge.RemoteSemanticMemoryGateway
import com.automindai.knowledge.MemorySyncWorkScheduler
import com.automindai.runtime.AndroidRuntimeWorkloadController
import com.automindai.runtime.AndroidHardwareSnapshot
import com.automindai.runtime.AndroidHardwareCollector
import com.automindai.runtime.AndroidRuntimeProfile
import com.automindai.runtime.AndroidAvatarMode
import com.automindai.avatar.MhrAvatar3DView
import com.automindai.avatar.AvatarPresentationState
import com.automindai.ecu.EcuBinaryInspectorActivity
import com.automindai.network.DeviceNetworkActivity
import com.automindai.storage.PhoneStorageActivity
import com.automindai.runtime.selectAndroidRuntimeProfile
import java.util.Locale
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import org.json.JSONObject

class MainActivity : Activity(), TextToSpeech.OnInitListener {
    private val runtimeWorkloads = AndroidRuntimeWorkloadController()
    private val embeddedModelManager: EmbeddedLocalModelManager
        get() = (application as AutoMindAIApplication).embeddedLocalModelManager
    private val ttsExecutor = Executors.newSingleThreadExecutor()
    private val speechCapture = AndroidPcmAudioRecorder()
    private val speechNetworkExecutor = Executors.newSingleThreadExecutor()
    private val speechCaptureActive = AtomicBoolean(false)
    // Serializes inference/profile work with a hard queue bound.
    private val localModelExecutor = ThreadPoolExecutor(
        1, 1, 0L, TimeUnit.MILLISECONDS, ArrayBlockingQueue(4)
    )
    // Lifecycle unload/close must not be rejected by inference queue saturation.
    private val modelLifecycleExecutor = Executors.newSingleThreadExecutor()
    private val modelUnloadScheduled = AtomicBoolean(false)
    // Coalesce the periodic DownloadManager status poll; never query it on the UI thread.
    private val qwenStatusRefreshScheduled = AtomicBoolean(false)
    private data class PendingModelProfile(
        val profile: AndroidRuntimeProfile,
        val availableRamMb: Long,
        val logicalCpuCores: Int
    )
    private val pendingModelProfile = AtomicReference<PendingModelProfile?>(null)
    private val profileUpdateScheduled = AtomicBoolean(false)
    private lateinit var cloudUrl: EditText
    private lateinit var cloudModel: EditText
    private lateinit var apiKey: EditText
    private lateinit var localUrl: EditText
    private lateinit var localModel: EditText
    private lateinit var chatGatewayUrl: EditText
    private lateinit var chatGatewayToken: EditText
    private lateinit var speechGatewayUrl: EditText
    private lateinit var speechGatewayToken: EditText
    private lateinit var memoryGatewayUrl: EditText
    private lateinit var memoryGatewayToken: EditText
    private lateinit var message: EditText
    private lateinit var wsEndpoint: EditText
    private lateinit var wsToken: EditText
    private lateinit var wsMessage: EditText
    private lateinit var wsStatus: TextView
    private lateinit var avatarRelayEndpoint: EditText
    private lateinit var avatarRelayToken: EditText
    private lateinit var avatarRelayStatus: TextView
    private lateinit var output: TextView
    private lateinit var hardwareSummary: TextView
    private lateinit var runtimeMonitor: AndroidRuntimeMonitor
    private lateinit var diagnostics: TextView
    private lateinit var emotionStatus: TextView
    private var localModelStatusView: TextView? = null
    private var offlineVoiceStatusView: TextView? = null
    private var avatarPortraitView: AvatarPortraitView? = null
    private var mhrAvatar3DView: MhrAvatar3DView? = null
    private var avatarModeButton: Button? = null
    private var avatar2DAnimationButton: Button? = null
    private var avatarPresentationStatus: TextView? = null
    private var latestAvatarProfile: AndroidRuntimeProfile? = null
    private var avatar3DReady = false
    private var activeAvatar3D = false
    private var manualAvatar3D: Boolean? = null
    private var avatar3DRequestedAsset: String? = null
    private var avatar3DLoadError: String = ""
    // The PCM envelope is a shared renderer input, updated locally at audio cadence.
    // It is never broadcast as avatar state and is not mistaken for phoneme timing.
    private var avatarActivityState: String = "idle"
    private var avatarSpeechEnvelopeAvailable: Boolean = false
    private var avatarSpeechMouthOpen: Float = 0f
    private var avatarSpeechViseme: String = "rest"
    private var qwenStatusView: TextView? = null
    private var qwenDownloadButton: Button? = null
    private var fasterWhisperButton: Button? = null
    private var sendMessageButton: Button? = null
    private var voiceConversationButton: Button? = null
    private var backgroundVoiceButton: Button? = null
    private var backgroundVoiceStartPending = false
    private var foregroundMicHandoffPending = false
    private var voiceConversationRecognizer: SpeechRecognizer? = null
    private var singleShotRecognizer: SpeechRecognizer? = null
    private var voiceConversationRecognizerSessionActive = false
    private var voiceStopBarrier: MicrophoneReleaseBarrier? = null
    private val voiceStopCallbacks = mutableListOf<() -> Unit>()
    private var voiceConversationEnabled = false
    private var voiceConversationStartPending = false
    private var voiceConversationAwaitingReply = false
    private var voiceConversationFailures = 0
    private val conversationHistory = mutableListOf<ConversationTurn>()
    private val mainHandler = Handler(Looper.getMainLooper())
    private val qwenStatusRefresh = object : Runnable {
        override fun run() {
            if (!isFinishing && !isDestroyed) {
                refreshQwenDownloadStatus()
                mainHandler.postDelayed(this, 1000L)
            }
        }
    }
    private val voiceConversationRestart = Runnable { startVoiceRecognitionCycle() }
    private val voiceRecognizerReleaseTimeout = Runnable {
        val barrier = voiceStopBarrier ?: return@Runnable
        if (barrier.isSpeechRecognizerReleased()) return@Runnable
        runCatching { voiceConversationRecognizer?.destroy() }
        voiceConversationRecognizer = null
        voiceConversationRecognizerSessionActive = false
        barrier.markSpeechRecognizerReleaseUnconfirmed()
        finishVoiceStopIfReady()
    }
    private val voiceRecognitionListener = object : RecognitionListener {
        override fun onReadyForSpeech(params: Bundle?) {
            if (!voiceConversationEnabled || voiceConversationAwaitingReply) return
            output.text = "Слушаю. Говорите после сигнала."
            publishAvatarState("listening")
        }

        override fun onBeginningOfSpeech() {
            if (voiceConversationEnabled && !voiceConversationAwaitingReply) {
                output.text = "Слушаю вашу реплику…"
                publishAvatarState("listening")
            }
        }

        override fun onRmsChanged(rmsdB: Float) = Unit
        override fun onBufferReceived(buffer: ByteArray?) = Unit

        override fun onEndOfSpeech() {
            if (voiceConversationEnabled && !voiceConversationAwaitingReply) {
                output.text = "Распознаю речь…"
            }
        }

        override fun onError(error: Int) {
            voiceConversationRecognizerSessionActive = false
            if (voiceStopBarrier != null) {
                acknowledgeVoiceRecognizerStopped()
                return
            }
            if (!voiceConversationEnabled || voiceConversationAwaitingReply) return
            if (error == SpeechRecognizer.ERROR_INSUFFICIENT_PERMISSIONS) {
                output.text = "Нет разрешения на микрофон. Голосовой разговор остановлен."
                stopVoiceConversation()
                return
            }
            if (error == SpeechRecognizer.ERROR_NO_MATCH ||
                error == SpeechRecognizer.ERROR_SPEECH_TIMEOUT) {
                scheduleVoiceRecognitionRestart(350L)
                return
            }
            voiceConversationFailures += 1
            if (voiceConversationFailures >= 8) {
                output.text = getString(R.string.voice_recognition_repeated_error)
                stopVoiceConversation()
                return
            }
            val delayMs = if (error == SpeechRecognizer.ERROR_RECOGNIZER_BUSY) 1_200L else 500L
            output.text = getString(R.string.voice_service_unavailable_retry, error)
            scheduleVoiceRecognitionRestart(delayMs)
        }

        override fun onResults(results: Bundle?) {
            voiceConversationRecognizerSessionActive = false
            if (voiceStopBarrier != null) {
                acknowledgeVoiceRecognizerStopped()
                return
            }
            if (!voiceConversationEnabled || voiceConversationAwaitingReply) return
            val recognized = results
                ?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)
                ?.firstOrNull()
                ?.trim()
                .orEmpty()
            if (recognized.isBlank()) {
                scheduleVoiceRecognitionRestart(350L)
                return
            }
            voiceConversationFailures = 0
            voiceConversationAwaitingReply = true
            message.setText(recognized.take(ConversationPrompt.MAX_CURRENT_TEXT_CHARS))
            publishAvatarState("thinking")
            val send = sendMessageButton
            if (send != null) {
                sendToAi(send)
            } else {
                output.text = "Поле отправки ещё не готово. Повторите реплику."
                onVoiceAssistantPlaybackFinished()
            }
        }

        override fun onPartialResults(partialResults: Bundle?) = Unit
        override fun onEvent(eventType: Int, params: Bundle?) = Unit
    }
    private val moodAnalyzer = ConversationMoodAnalyzer()
    @Volatile private var lastMoodState = ConversationMoodAnalyzer.State()
    private lateinit var settings: EncryptedAiSettings
    private lateinit var socket: ChatSocketClient
    private lateinit var federation: DeviceFederationRuntime
    private val federationSubscriptions = mutableListOf<AutoCloseable>()
    private val avatarRelay = AvatarRelayClient(
        onState = { state -> mainHandler.post {
            if (::avatarRelayStatus.isInitialized) avatarRelayStatus.text = state
        } },
        onSessionReady = { mainHandler.post { publishAvatarState("idle") } },
        onError = { error -> mainHandler.post {
            if (::output.isInitialized) output.text = getString(R.string.main_activity_65, error)
        } }
    )
    private val activeAvatarTurn = AtomicReference<String?>(null)
    private val pendingAvatarTurn = AtomicReference<String?>(null)
    private val voiceOutput = VoiceOutput(object : VoiceOutput.Listener {
        override fun onTextRange(fragment: String) {
            updateAvatarSpeechViseme(fragment)
        }

        override fun onUtteranceStarted(utterance: VoiceOutput.UtteranceStart) {
            avatarSpeechViseme = "rest"
            // A new TTS generation interrupts any previous avatar speech turn.
            activeAvatarTurn.getAndSet(null)?.let {
                avatarRelay.sendSpeechEnded(it)
                publishFederatedVoiceEvent("speech.ended", it)
            }
            pendingAvatarTurn.set("android-${utterance.requestId}")
        }

        override fun onPlaybackStarted(requestId: Long) {
            voiceConversationAwaitingReply = true
            mainHandler.removeCallbacks(voiceConversationRestart)
            val turnId = pendingAvatarTurn.getAndSet(null) ?: "android-$requestId"
            if (activeAvatarTurn.compareAndSet(null, turnId)) {
                avatarRelay.sendSpeechStarted(turnId, System.currentTimeMillis())
                publishFederatedVoiceEvent("speech.started", turnId)
                publishAvatarState("speaking")
            }
        }

        override fun onOfflineVoiceChanged(available: Boolean, description: String) {
            mainHandler.post {
                offlineVoiceStatusView?.text = description
            }
        }

        override fun onSpeakingChanged(speaking: Boolean) {
            if (speaking) {
                voiceConversationAwaitingReply = true
                mainHandler.removeCallbacks(voiceConversationRestart)
            } else {
                finishAssistantSpeechTurn()
            }
        }

        override fun onError(message: String) {
            mainHandler.post {
                // Keep a successfully generated local answer visible. Audio failure
                // is shown beside the avatar instead of replacing the chat response.
                offlineVoiceStatusView?.text = "Офлайн-озвучивание: $message"
                // Some TTS failures do not emit onSpeakingChanged(false).
                finishAssistantSpeechTurn()
            }
        }
    })
    @Volatile private var tts: TextToSpeech? = null
    @Volatile private var ttsInitStatus: Int? = null
    @Volatile private var ttsReady = false

    companion object {
        private const val AUDIO_PERMISSION_REQUEST = 410
        private const val SPEECH_REQUEST = 411
        private const val FASTER_WHISPER_PERMISSION_REQUEST = 412
        private const val BACKGROUND_VOICE_NOTIFICATION_PERMISSION_REQUEST = 413
        private const val VOICE_RECOGNIZER_RELEASE_TIMEOUT_MS = 2_500L
        private const val KEY_QWEN_SETUP_PROMPT_SHOWN = "qwen_setup_prompt_shown"
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        settings = EncryptedAiSettings(this)
        conversationHistory += settings.readConversationHistory()
        buildInterface()
        // Validation APKs may omit the optional 639 MiB model asset. Keep that
        // distinct from a failed install and offer an explicit release-only setup prompt.
        runCatching { modelLifecycleExecutor.execute {
            val installedBefore = QwenModelDownload.isInstalled(applicationContext)
            val bundledAssetAvailable = QwenModelDownload.hasBundledAsset(applicationContext)
            val legacyModelAvailable = java.io.File(filesDir, "models/automindai.gguf").isFile
            if (!installedBefore) {
                if (bundledAssetAvailable) QwenModelDownload.installBundledAsset(applicationContext)
                else QwenModelDownload.markBundledAssetMissing(applicationContext)
            }
            val installedAfter = QwenModelDownload.isInstalled(applicationContext)
            val stateAfterProvisioning = QwenModelDownload.snapshot(applicationContext).state
            mainHandler.post {
                if (!isFinishing && !isDestroyed) {
                    refreshQwenDownloadStatus()
                    val promptAlreadyShown = getPreferences(MODE_PRIVATE)
                        .getBoolean(KEY_QWEN_SETUP_PROMPT_SHOWN, false)
                    if (!installedAfter && !bundledAssetAvailable && !legacyModelAvailable &&
                        QwenDownloadPresentation.shouldPromptForModelSetup(
                            stateAfterProvisioning,
                            promptAlreadyShown,
                            isDebugBuild = (applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE) != 0
                        )) maybePromptForQwenModelSetup()
                }
            }
        } }
        federation = (application as AutoMindAIApplication).deviceFederation
        federationSubscriptions += federation.subscribe(DeviceFederationModule.CHAT) { event ->
            val incomingText = event.payload.optString("text").take(20_000)
            if (incomingText.isNotBlank()) {
                output.text = getString(R.string.main_activity_64, event.sourceDeviceId, incomingText)
            }
        }
        federationSubscriptions += federation.subscribe(DeviceFederationModule.AVATAR) { event ->
            val state = event.payload.optString("state").take(32)
            if (::emotionStatus.isInitialized && state.isNotBlank()) {
                emotionStatus.text = getString(R.string.main_activity_63, state)
            }
        }
        federationSubscriptions += federation.subscribe(DeviceFederationModule.VOICE) { event ->
            if (::emotionStatus.isInitialized) {
                emotionStatus.text = when (event.type) {
                    "speech.started" -> "На удалённом устройстве началась речь."
                    "speech.ended" -> "На удалённом устройстве речь завершена."
                    else -> emotionStatus.text
                }
            }
        }
        // Subscribe the remaining federated channels as well. These handlers
        // surface remote events without pretending that unsupported workflows
        // (remote model execution or live trading) are implemented on Android.
        federationSubscriptions += federation.subscribe(DeviceFederationModule.SYSTEM) { event ->
            val summary = "Система · " + event.type + "\n" + event.payload.toString().take(1_500)
            if (::diagnostics.isInitialized) {
                diagnostics.visibility = View.VISIBLE
                diagnostics.text = summary
            }
        }
        federationSubscriptions += federation.subscribe(DeviceFederationModule.AGENTS) { event ->
            if (::output.isInitialized) {
                output.text = getString(R.string.main_activity_62, event.type, event.payload.toString().take(2_000))
            }
        }
        federationSubscriptions += federation.subscribe(DeviceFederationModule.MODEL) { event ->
            when (event.type) {
                "model.infer.request" -> handleFederatedModelRequest(event)
                "model.infer.response" -> if (::output.isInitialized) {
                    output.text = getString(R.string.main_activity_61, event.payload.toString().take(2_000))
                }
            }
        }
        federationSubscriptions += federation.subscribe(DeviceFederationModule.TRADING) { event ->
            if (::output.isInitialized) {
                output.text = getString(R.string.main_activity_60, event.type, event.payload.toString().take(2_000))
            }
        }

        socket = ChatSocketClient(
            onState = { state -> runOnUiThread { wsStatus.text = state } },
            onText = { text ->
                runOnUiThread {
                    output.text = getString(R.string.main_activity_59, text)
                    speak(text)
                }
            },
            onError = { error -> runOnUiThread {
                if (error.startsWith("Сервер отклонил bearer-токен")) {
                    runCatching { settings.saveChatWebSocketToken("") }
                }
                output.text = getString(R.string.main_activity_58, error)
            } }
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

        // The monitor refreshes the hardware profile on power, battery and
        // thermal events. It is started/stopped with the Activity lifecycle.
        runtimeMonitor = AndroidRuntimeMonitor(this) { hardware ->
            if (!isFinishing && !isDestroyed) {
                updateHardwareInfo(
                    hardware,
                    hardware.selectAndroidRuntimeProfile(
                        // The MHR GLB and Filament backend are packaged in this APK.
                        // Actual renderer/model readiness is checked asynchronously
                        // before the 3D surface replaces the visible 2D fallback.
                        avatar3DAvailable = true
                    )
                )
            }
        }
    }

    private fun buildInterface() {
        val bg = getColor(R.color.automind_background)
        val panel = getColor(R.color.automind_surface)
        val elevated = getColor(R.color.automind_surface_elevated)
        val blue = getColor(R.color.automind_accent)
        val cyan = getColor(R.color.automind_accent_bright)
        val white = getColor(R.color.automind_text_primary)
        val muted = getColor(R.color.automind_text_secondary)
        val green = getColor(R.color.automind_success)

        fun card(parent: LinearLayout, padding: Int = 16): LinearLayout {
            return LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(padding, padding, padding, padding)
                background = android.graphics.drawable.GradientDrawable().apply {
                    setColor(panel)
                    setStroke(1, getColor(R.color.automind_border))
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
        label(header, "AutoMindAI", 25f, white, true)
        label(header, "Интеллектуальный ассистент для диагностики, анализа и тюнинга", 12f, muted)
        label(header, "ЛОКАЛЬНЫЙ ИИ  •  НЕ ПРОВЕРЕНО       ОБЛАКО  •  НЕ ПРОВЕРЕНО", 11f, cyan, true)

        val metrics = card(root, 12)
        label(metrics, "МОНИТОРИНГ УСТРОЙСТВА", 11f, cyan, true)
        hardwareSummary = TextView(this).apply {
            text = "Сбор характеристик устройства…"
            textSize = 13f
            setTextColor(white)
        }
        metrics.addView(hardwareSummary)
        val diagnosticsToggle = Button(this).apply { text = "Диагностика устройства  ▾"; isAllCaps = false; id = R.id.diagnostics_toggle }
        diagnostics = TextView(this).apply {
            id = R.id.diagnostics_content
            contentDescription = "device-diagnostics"
            text = "Ожидание данных…"
            textSize = 12f
            setTextColor(muted)
            visibility = View.GONE
        }
        diagnosticsToggle.setOnClickListener {
            val show = diagnostics.visibility != View.VISIBLE
            diagnostics.visibility = if (show) View.VISIBLE else View.GONE
            diagnosticsToggle.text = if (show) "Диагностика устройства  ▴" else "Диагностика устройства  ▾"
        }
        metrics.addView(diagnosticsToggle)
        metrics.addView(diagnostics)

        var openSettingsPanel: (() -> Unit)? = null
        var openChatComposer: (() -> Unit)? = null
        val navigation = card(root, 12)
        label(navigation, "РАЗДЕЛЫ AUTOMINDAI", 11f, cyan, true)
        val navScroll = HorizontalScrollView(this)
        val navRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        AndroidModuleRegistry.modules.forEach { module ->
            val button = Button(this).apply {
                text = module.title
                isAllCaps = false
                setTextColor(white)
                contentDescription = "${module.title}: ${AndroidModuleRegistry.stateLabel(module.state)}"
                background = android.graphics.drawable.GradientDrawable().apply {
                    setColor(elevated)
                    setStroke(1, if (module.state == AndroidModuleState.READY) green else blue)
                    cornerRadius = 20f
                }
                setOnClickListener {
                    when (module.entryPoint) {
                        AndroidModuleEntryPoint.ECU_BINARY_INSPECTOR ->
                            startActivity(Intent(this@MainActivity, EcuBinaryInspectorActivity::class.java))
                        AndroidModuleEntryPoint.DEVICE_DIAGNOSTICS -> {
                            diagnostics.visibility = View.VISIBLE
                            diagnosticsToggle.text = "Диагностика устройства  ▴"
                            output.text = getString(R.string.main_activity_57, module.description)
                        }
                        AndroidModuleEntryPoint.CHAT -> {
                            openChatComposer?.invoke()
                            output.text = getString(R.string.main_activity_56, module.description)
                        }
                        AndroidModuleEntryPoint.VOICE_INPUT -> {
                            output.text = getString(R.string.main_activity_55)
                            startSpeechInput()
                        }
                        AndroidModuleEntryPoint.KNOWLEDGE_LIBRARY ->
                            startActivity(Intent(this@MainActivity, com.automindai.knowledge.KnowledgeLibraryActivity::class.java))
                        AndroidModuleEntryPoint.AVATAR -> {
                            openSettingsPanel?.invoke()
                            output.text = getString(R.string.main_activity_54, module.description)
                        }
                        AndroidModuleEntryPoint.DEVICE_NETWORK -> {
                            startActivity(Intent(this@MainActivity, DeviceNetworkActivity::class.java))
                        }
                        AndroidModuleEntryPoint.PHONE_STORAGE -> {
                            startActivity(Intent(this@MainActivity, PhoneStorageActivity::class.java))
                        }
                        AndroidModuleEntryPoint.TRAINING_ENGINE -> {
                            startActivity(Intent(this@MainActivity, com.automindai.training.TrainingEngineActivity::class.java))
                        }
                        AndroidModuleEntryPoint.DEV_AGENT -> {
                            startActivity(Intent(this@MainActivity, DevAgentActivity::class.java))
                        }
                        AndroidModuleEntryPoint.SETTINGS -> {
                            openSettingsPanel?.invoke()
                            output.text = getString(R.string.main_activity_53)
                        }
                        AndroidModuleEntryPoint.HOME ->
                            output.text = getString(R.string.main_activity_52, module.description)
                        AndroidModuleEntryPoint.INFORMATION ->
                            startActivity(Intent(this@MainActivity, AndroidModuleInfoActivity::class.java)
                                .putExtra(AndroidModuleInfoActivity.EXTRA_MODULE_ID, module.id))
                    }
                }
            }
            navRow.addView(button, LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { rightMargin = 8 })
        }
        navScroll.addView(navRow)
        navigation.addView(navScroll)

        val assistant = card(root, 18)
        label(assistant, "ЦИФРОВОЙ АССИСТЕНТ", 12f, cyan, true)
        val avatarFrame = android.widget.FrameLayout(this).apply {
            background = android.graphics.drawable.GradientDrawable().apply {
                setColor(getColor(R.color.automind_surface))
                setStroke(2, blue)
                cornerRadius = 18f
            }
            clipToOutline = true
        }
        val mhr3D = MhrAvatar3DView(this, object : MhrAvatar3DView.Listener {
            override fun onModelState(rendererAvailable: Boolean, modelReady: Boolean, detail: String) {
                avatar3DReady = modelReady
                avatar3DLoadError = detail
                if (::runtimeMonitor.isInitialized && !isFinishing && !isDestroyed) {
                    runtimeMonitor.refresh()
                } else {
                    latestAvatarProfile?.let(::applyAvatarPresentationMode)
                }
            }
        })
        mhrAvatar3DView = mhr3D
        // Keep the 3D SurfaceView attached behind the photo. The model is loaded
        // only after hardware admission; 2D remains visible until GLB and Filament
        // are both ready.
        avatarFrame.addView(mhr3D, android.widget.FrameLayout.LayoutParams(
            android.widget.FrameLayout.LayoutParams.MATCH_PARENT,
            android.widget.FrameLayout.LayoutParams.MATCH_PARENT
        ))

        val portrait = AvatarPortraitView(this).apply {
            contentDescription = "2D-фотография цифрового ассистента AutoMindAI"
            setPortraitStyle(AvatarPortraitView.Style.CLASSIC)
            activity = AvatarPortraitMotion.IDLE
            background = android.graphics.drawable.GradientDrawable().apply {
                setColor(getColor(R.color.automind_surface))
                setStroke(2, blue)
                cornerRadius = 18f
            }
            clipToOutline = true
        }
        avatarPortraitView = portrait
        avatarFrame.addView(portrait, android.widget.FrameLayout.LayoutParams(
            android.widget.FrameLayout.LayoutParams.MATCH_PARENT,
            android.widget.FrameLayout.LayoutParams.MATCH_PARENT
        ))
        assistant.addView(avatarFrame, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            (240 * resources.displayMetrics.density).toInt()
        ).apply { bottomMargin = (8 * resources.displayMetrics.density).toInt() })

        val portraitStyleButton = Button(this).apply {
            isAllCaps = false
            text = getString(R.string.main_activity_51)
            setOnClickListener {
                val canUse3D = latestAvatarProfile?.avatarMode == AndroidAvatarMode.THREE_DIMENSIONAL &&
                    avatar3DReady
                if (activeAvatar3D) {
                    manualAvatar3D = false
                } else if (canUse3D) {
                    manualAvatar3D = true
                } else {
                    output.text = getString(R.string.main_activity_50)
                    return@setOnClickListener
                }
                latestAvatarProfile?.let(::applyAvatarPresentationMode)
            }
        }
        avatarModeButton = portraitStyleButton
        assistant.addView(portraitStyleButton, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ))

        val portraitAnimationButton = Button(this).apply {
            isAllCaps = false
            isEnabled = true
            text = getString(R.string.main_activity_49)
            setOnClickListener {
                if (activeAvatar3D) {
                    output.text = getString(R.string.avatar_switch_to_2d_first)
                    return@setOnClickListener
                }
                val nextStyle = when (portrait.style) {
                    AvatarPortraitView.Style.CLASSIC -> AvatarPortraitView.Style.EXPRESSIVE
                    AvatarPortraitView.Style.EXPRESSIVE -> if (portrait.hasTechAnimation) {
                        AvatarPortraitView.Style.TECH
                    } else {
                        AvatarPortraitView.Style.CLASSIC
                    }
                    AvatarPortraitView.Style.TECH -> AvatarPortraitView.Style.CLASSIC
                }
                portrait.setPortraitStyle(nextStyle)
                this@apply.text = when (nextStyle) {
                    AvatarPortraitView.Style.CLASSIC -> "2D режим: фото"
                    AvatarPortraitView.Style.EXPRESSIVE -> "2D режим: живая мимика"
                    AvatarPortraitView.Style.TECH -> "2D режим: GIF"
                }
                avatarPresentationStatus?.text = avatarModeDescription()
            }
        }
        avatar2DAnimationButton = portraitAnimationButton
        assistant.addView(portraitAnimationButton, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
        ))

        avatarPresentationStatus = TextView(this).apply {
            text = avatarModeDescription()
            textSize = 12f
            setTextColor(muted)
            setPadding(0, 6, 0, 2)
        }
        assistant.addView(avatarPresentationStatus)
        action(assistant, "Проверить Bevy 3D (эксперимент, Rust)") {
            val bevyLibrary = java.io.File(
                applicationInfo.nativeLibraryDir,
                "libautomindai_bevy_mhr_preview.so"
            )
            if (!bevyLibrary.isFile) {
                output.text = getString(R.string.main_activity_48)
                return@action
            }
            startActivity(Intent(this@MainActivity, BevyAvatarActivity::class.java))
        }
        label(assistant, "Bevy — отдельный тестовый Rust-экран. Он запускается только при наличии встроенной native-библиотеки; основной Filament MHR-аватар остаётся независимым режимом.", 12f, muted)
        label(assistant, "2D — фотографический портрет. 3D — настоящая MHR-модель с 126 костями и родными facial morph targets. При нехватке графики, памяти или при ошибке рендера приложение автоматически остаётся в 2D.", 12f, muted)
        emotionStatus = TextView(this).apply {
            text = "Оценка настроения: ожидаю сообщение"
            textSize = 12f
            setTextColor(muted)
            setPadding(0, 10, 0, 2)
        }
        assistant.addView(emotionStatus)

        val status = card(root, 16)
        label(status, "СТАТУС ЛОКАЛЬНОЙ СИСТЕМЫ", 18f, white, true)
        label(status, "● Android runtime доступен", 13f, green)
        localModelStatusView = TextView(this).apply {
            text = "Локальная Qwen3 0.6B: проверяю установку…"
            textSize = 12f
            setTextColor(muted)
            setPadding(0, 3, 0, 7)
        }
        status.addView(localModelStatusView)
        offlineVoiceStatusView = TextView(this).apply {
            text = "Офлайн-голос Android: проверяю русский голос…"
            textSize = 12f
            setTextColor(muted)
            setPadding(0, 3, 0, 7)
        }
        status.addView(offlineVoiceStatusView)
        label(status, "Чат и память SQLite работают локально. Интернет, серверный LLM, Faster-Whisper и Qwen3-TTS Gateway для обычного диалога не требуются.", 12f, muted)

        val task = card(root, 16)
        label(task, "ТЕКУЩАЯ ЗАДАЧА", 16f, white, true)
        label(task, "Готов к работе. Задайте запрос голосом или текстом.", 13f, muted)

        val composer = card(root, 14)
        label(composer, "ГОЛОСОВОЙ И ТЕКСТОВЫЙ ДИАЛОГ", 11f, cyan, true)
        message = EditText(this).apply {
            id = R.id.composer_input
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
        action(composer, "Голосовой ввод Android (одна фраза)") { startSpeechInput() }.id = R.id.speech_input
        voiceConversationButton = action(composer, "Начать голосовой разговор") {
            voiceConversationButton?.let(::toggleVoiceConversation)
        }
        backgroundVoiceButton = action(composer, "Запустить фоновый голосовой режим") {
            toggleBackgroundVoice()
        }
        label(
            composer,
            "Фоновый голос продолжает работу через системное уведомление с кнопкой остановки. " +
                "Требуются разрешения микрофона и уведомлений, а также настроенный Chat Gateway, облачный API или локальный OpenAI-совместимый сервер.",
            12f, muted
        )
        fasterWhisperButton = action(composer, "Запись → Faster-Whisper") { }
        fasterWhisperButton?.setOnClickListener { button ->
            (button as? Button)?.let { toggleFasterWhisperCapture(it) }
        }
        val send = action(composer, "Отправить") { }.apply { id = R.id.send_message }
        sendMessageButton = send
        send.setOnClickListener { sendToAi(send) }
        action(composer, getString(R.string.chat_clear_history_button)) {
            conversationHistory.clear()
            runCatching { settings.clearConversationHistory() }
                .onSuccess {
                    output.text = getString(R.string.chat_history_cleared)
                }
                .onFailure {
                    output.text = getString(R.string.chat_history_clear_failed, it.message ?: getString(R.string.android_error_fallback))
                }
        }
        output = TextView(this).apply {
            id = R.id.assistant_output
            text = "Ответы ассистента появятся здесь."
            textSize = 14f
            setTextColor(white)
            setPadding(0, 14, 0, 8)
        }
        composer.addView(output)
        openChatComposer = {
            scroll.post {
                scroll.smoothScrollTo(0, composer.top)
                message.requestFocus()
            }
        }

        val settingsPanel = card(root, 14)
        val settingsToggle = Button(this).apply { text = "Подключения и настройки ▾"; isAllCaps = false }
        settingsPanel.addView(settingsToggle)
        val settingsContent = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; visibility = View.GONE }
        settingsToggle.setOnClickListener {
            val show = settingsContent.visibility != View.VISIBLE
            settingsContent.visibility = if (show) View.VISIBLE else View.GONE
            settingsToggle.text = if (show) "Подключения и настройки ▴" else "Подключения и настройки ▾"
        }
        openSettingsPanel = {
            settingsContent.visibility = View.VISIBLE
            settingsToggle.text = "Подключения и настройки ▴"
            scroll.post { scroll.smoothScrollTo(0, settingsPanel.top) }
        }
        label(settingsContent, "Локальный ИИ AutoMindAI", 16f, white, true)
        label(
            settingsContent,
            "Основной чат работает на телефоне через Qwen3 0.6B GGUF. Успешные диалоги сохраняются в приватную SQLite-память и используются в следующих ответах. После установки модели чат и память работают офлайн; серверные и облачные адреса для генерации не используются.",
            12f, muted
        )
        label(settingsContent, "Дополнительные сетевые подключения (не используются локальным чатом)", 13f, muted, true)
        cloudUrl = field(settingsContent, "Дополнительный Cloud HTTPS base URL", settings.readChatBaseUrl())
        cloudModel = field(settingsContent, "Cloud model ID", settings.readChatModel())
        val qwenWorkspaceId = field(settingsContent, "Qwen4 Workspace ID (Singapore / ap-southeast-1)", settings.readQwenWorkspaceId())
        apiKey = field(settingsContent, "Cloud API key (Android Keystore)", "")
        apiKey.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        action(settingsContent, "Применить профиль Qwen4 · Singapore") {
            val workspaceId = qwenWorkspaceId.text.toString().trim()
            val endpoint = Qwen4ProviderProfile.singaporeBaseUrl(workspaceId)
            if (endpoint == null) {
                output.text = getString(R.string.main_activity_47)
            } else {
                cloudUrl.setText(endpoint)
                cloudModel.setText(Qwen4ProviderProfile.MODEL_ID)
                settings.saveQwenWorkspaceId(workspaceId)
                settings.saveChatBaseUrl(endpoint)
                settings.saveChatModel(Qwen4ProviderProfile.MODEL_ID)
                output.text = getString(R.string.main_activity_46)
            }
        }
        localUrl = field(settingsContent, "Local OpenAI-compatible server", settings.readLocalChatBaseUrl())
        localModel = field(settingsContent, "Local model", settings.readLocalChatModel())
        label(settingsContent, getString(R.string.chat_gateway_section_title), 14f, white, true)
        label(settingsContent, getString(R.string.chat_gateway_description), 12f, muted)
        chatGatewayUrl = field(
            settingsContent,
            getString(R.string.chat_gateway_url_label),
            settings.readChatGatewayUrl()
        )
        chatGatewayToken = field(settingsContent, getString(R.string.chat_gateway_token_label), "")
        chatGatewayToken.inputType =
            android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        action(settingsContent, getString(R.string.chat_gateway_remove_token)) {
            settings.saveChatGatewayToken("")
            chatGatewayToken.text.clear()
            output.text = getString(R.string.chat_gateway_token_removed)
        }
        action(settingsContent, "Сохранить настройки ИИ") {
            val cloudEndpoint = cloudUrl.text.toString().trim()
            val cloudName = cloudModel.text.toString().trim()
            val localEndpoint = localUrl.text.toString().trim()
            val localName = localModel.text.toString().trim()
            val gatewayEndpoint = chatGatewayUrl.text.toString().trim()
            val gatewayError = if (gatewayEndpoint.isBlank()) null
                else OpenAiChatEndpointPolicy.validateGatewayBaseUrl(gatewayEndpoint)
            val cloudError = if (cloudEndpoint.isBlank()) null
                else OpenAiChatEndpointPolicy.validateCloudBaseUrl(cloudEndpoint)
            val localError = if (localEndpoint.isBlank()) null
                else OpenAiChatEndpointPolicy.validateLocalBaseUrl(localEndpoint)
            when {
                cloudError != null -> output.text = cloudError
                cloudEndpoint.isNotBlank() && cloudName.isBlank() -> output.text = getString(R.string.main_activity_45)
                gatewayError != null -> output.text = gatewayError
                localError != null -> output.text = localError
                localEndpoint.isNotBlank() && localName.isBlank() -> output.text = "Укажите имя локальной модели."
                else -> {
                    settings.saveChatBaseUrl(cloudEndpoint)
                    settings.saveChatModel(cloudName)
                    settings.saveLocalChatBaseUrl(localEndpoint)
                    settings.saveLocalChatModel(localName)
                    settings.saveChatGatewayUrl(gatewayEndpoint)
                    settings.saveQwenWorkspaceId(qwenWorkspaceId.text.toString().trim())
                    val secret = apiKey.text.toString()
                    val gatewaySecret = chatGatewayToken.text.toString()
                    if (secret.isBlank() && gatewaySecret.isBlank()) {
                        output.text = getString(R.string.main_activity_44)
                    } else {
                        val accepted = runtimeWorkloads.submitInteractive {
                            runCatching {
                                if (secret.isNotBlank()) settings.saveApiKey(secret)
                                if (gatewaySecret.isNotBlank()) settings.saveChatGatewayToken(gatewaySecret)
                            }
                                .onSuccess {
                                    runOnUiThread {
                                        apiKey.text.clear()
                                        chatGatewayToken.text.clear()
                                        output.text = getString(R.string.main_activity_43)
                                    }
                                }
                                .onFailure { error -> runOnUiThread {
                                    output.text = getString(R.string.main_activity_42, error.message)
                                } }
                        }
                        if (!accepted) output.text = getString(R.string.main_activity_41)
                    }
                }
            }
        }
        label(
            settingsContent,
            "Для Qwen4 укажите Workspace ID и API-ключ Model Studio одного региона. Для Singapore используется workspace-specific endpoint. Совместимый HTTPS endpoint другого провайдера тоже поддерживается.",
            12f, muted
        )
        label(settingsContent, "Локальный сервер распознавания речи Faster-Whisper", 14f, white, true)
        speechGatewayUrl = field(settingsContent, "Speech Gateway HTTPS URL", settings.readSpeechGatewayUrl())
        speechGatewayToken = field(settingsContent, "Speech Gateway bearer token (Android Keystore)", "")
        speechGatewayToken.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        action(settingsContent, "Сохранить Speech Gateway (Faster-Whisper + Qwen3-TTS)") {
            val endpoint = speechGatewayUrl.text.toString().trim()
            val validation = SpeechEngineGateway.validateBaseUrl(endpoint)
            if (validation != null) {
                output.text = validation
            } else {
                runCatching {
                    settings.saveSpeechGatewayUrl(endpoint)
                    val token = speechGatewayToken.text.toString()
                    if (token.isNotBlank()) settings.saveSpeechGatewayToken(token)
                    speechGatewayToken.text.clear()
                }.onSuccess {
                    output.text = getString(R.string.main_activity_40)
                }.onFailure { output.text = getString(R.string.main_activity_39, it.message) }
            }
        }
        label(
            settingsContent,
            "Обычный чат и озвучивание работают локально через встроенную Qwen3 0.6B и установленный офлайн-голос Android. Speech Gateway — отдельная необязательная сетевая возможность и не блокирует локальный диалог.",
            12f, muted
        )
        label(settingsContent, "Семантическая память PostgreSQL + Qdrant", 14f, white, true)
        memoryGatewayUrl = field(settingsContent, "Memory Gateway HTTPS URL", settings.readMemoryGatewayUrl())
        memoryGatewayToken = field(settingsContent, "Memory Gateway bearer token (Android Keystore)", "")
        memoryGatewayToken.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        action(settingsContent, "Сохранить настройки памяти") {
            val endpoint = memoryGatewayUrl.text.toString().trim()
            val validation = RemoteSemanticMemoryGateway.validateBaseUrl(endpoint)
            if (validation != null) {
                output.text = validation
            } else {
                runCatching {
                    settings.saveMemoryGatewayUrl(endpoint)
                    val token = memoryGatewayToken.text.toString()
                    if (token.isNotBlank()) settings.saveMemoryGatewayToken(token)
                    memoryGatewayToken.text.clear()
                }.onSuccess {
                    if (getSharedPreferences("knowledge_sync", MODE_PRIVATE).getBoolean("enabled", false)) {
                        MemorySyncWorkScheduler.enqueueNow(applicationContext)
                    }
                    output.text = getString(R.string.main_activity_38)
                }.onFailure { output.text = getString(R.string.main_activity_37, it.message) }
            }
        }
        label(
            settingsContent,
            "Локальная SQLite остаётся доступной без интернета. Серверный семантический поиск подключается дополнительно и не блокирует диалог при недоступности сервера.",
            12f, muted
        )
        label(settingsContent, "Встроенная локальная модель Qwen3 0.6B", 14f, white, true)
        val qwenStatus = TextView(this).apply {
            setTextColor(muted)
            textSize = 12f
        }
        qwenStatusView = qwenStatus
        settingsContent.addView(qwenStatus)
        qwenDownloadButton = action(settingsContent, "Установить Qwen3 0.6B (около 610 МБ)") {
            val currentState = QwenModelDownload.snapshot(this).state
            val completedTransferAvailable = QwenModelDownload.hasCompletedTransfer(this)
            when {
                currentState == QwenModelDownload.STATE_INSTALLING -> {
                    output.text = "Установка Qwen3 уже выполняется. Дождитесь результата проверки SHA-256."
                }
                completedTransferAvailable -> {
                    // The bytes are already on the device. Retry the installer only;
                    // never enqueue a second 609 MiB download for this case.
                    refreshQwenDownloadStatus(retryFailed = true)
                }
                currentState == QwenModelDownload.STATE_QUEUED -> {
                    AlertDialog.Builder(this)
                        .setTitle("Отменить загрузку?")
                        .setMessage("Текущая загрузка модели будет остановлена.")
                        .setNegativeButton("Продолжить", null)
                        .setPositiveButton("Отменить загрузку") { _, _ ->
                            QwenModelDownload.cancel(this)
                            refreshQwenDownloadStatus()
                        }.show()
                }
                else -> {
                    if (QwenModelDownload.isInstalled(this)) {
                        refreshQwenDownloadStatus()
                    } else {
                        AlertDialog.Builder(this)
                            .setTitle("Загрузить локальную модель?")
                            .setMessage("Qwen3 0.6B Instruct Q8_0: 639 446 688 байт. Загрузка только по Wi-Fi. Перед установкой проверяются точный размер и SHA-256.")
                            .setNegativeButton("Отмена", null)
                            .setPositiveButton("Загрузить") { _, _ ->
                                enqueueQwenModelDownload()
                            }.show()
                    }
                }
            }
        }
        refreshQwenDownloadStatus()
        label(settingsContent, "WebSocket-сервер", 16f, white, true)
        wsEndpoint = field(settingsContent, "Защищённый адрес сервера", "")
        wsEndpoint.id = R.id.websocket_endpoint
        wsEndpoint.hint = "wss://адрес-сервера/ws"
        wsToken = field(settingsContent, "Bearer-токен WebSocket (шифруется в Android Keystore)", "")
        wsToken.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
        wsToken.hint = "Токен от администратора WebSocket-шлюза"
        wsStatus = TextView(this).apply { text = "Отключено"; setTextColor(muted) }
        settingsContent.addView(wsStatus)
        val wsButtons = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        wsButtons.addView(Button(this).apply {
            text = "Подключить"; isAllCaps = false; id = R.id.websocket_connect
            setOnClickListener { connectToServer() }
        }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        wsButtons.addView(Button(this).apply {
            text = "Отключить"; isAllCaps = false; id = R.id.websocket_disconnect
            setOnClickListener { if (::socket.isInitialized) socket.disconnect() }
        }, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f))
        settingsContent.addView(wsButtons)
        wsMessage = field(settingsContent, "Сообщение WebSocket / выбранному устройству", "")
        action(settingsContent, "Отправить через WebSocket") { sendToSocket() }
        action(settingsContent, "Отправить через федеративную сеть на выбранное устройство") {
            val text = wsMessage.text.toString().trim()
            if (text.isBlank()) {
                output.text = "Введите сообщение для отправки."
            } else {
                val sent = federation.sendToConfiguredTarget(
                    DeviceFederationModule.CHAT,
                    "chat.message",
                    JSONObject().put("text", text).put("conversation_id", "android")
                        .put("sent_at", System.currentTimeMillis())
                )
                output.text = if (sent) "Сообщение принято локальным WebSocket-клиентом федеративной сети. Доставка ожидает ACK Gateway."
                    else "Федеративная сеть не подключена или не задан целевой Device ID."
                if (sent) wsMessage.text.clear()
            }
        }

        label(settingsContent, "3D-аватар • защищённый мобильный relay", 16f, white, true)
        label(settingsContent, "Нужен отдельный WSS-шлюз с проверкой bearer-токена. Локальный UE5-порт сюда не подходит.", 12f, muted)
        avatarRelayEndpoint = field(settingsContent, "Avatar relay WSS URL", "")
        avatarRelayEndpoint.hint = "wss://server.example/mobile/avatar/ws"
        avatarRelayToken = field(settingsContent, "Avatar relay bearer token (Android Keystore)", "")
        avatarRelayToken.inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
        avatarRelayStatus = TextView(this).apply {
            text = "Аватар не подключён"
            textSize = 12f
            setTextColor(muted)
        }
        settingsContent.addView(avatarRelayStatus)
        action(settingsContent, "Подключить 3D-аватар") { connectAvatarRelay() }
        action(settingsContent, "Отключить 3D-аватар") { avatarRelay.disconnect() }
        label(settingsContent, "Пока передаются только состояние, эмоции и начало/окончание речи. Точная синхронизация viseme требует аудиотаймингов от TTS.", 12f, muted)
        label(settingsContent, "Диагностика устройства отображается в карточке мониторинга.", 12f, muted)
        settingsPanel.addView(settingsContent)

        label(root, "AutoMindAI • единая визуальная система Windows / Android", 10f, muted)
        val appVersion = packageManager.getPackageInfo(packageName, 0)
        label(root, "Версия ${appVersion.versionName ?: "неизвестна"} • сборка ${appVersion.versionCode}", 10f, muted)
        setContentView(scroll)
    }

    private fun sendToAi(send: Button) {
        val text = message.text.toString().trim()
        if (text.isEmpty()) {
            output.text = "Введите сообщение."
            onVoiceAssistantPlaybackFinished()
            return
        }
        if (text.length > ConversationPrompt.MAX_CURRENT_TEXT_CHARS) {
            output.text = getString(R.string.chat_message_too_long, ConversationPrompt.MAX_CURRENT_TEXT_CHARS)
            onVoiceAssistantPlaybackFinished()
            return
        }

        // A new user turn pauses microphone capture until the assistant finishes speaking.
        avatarSpeechViseme = "rest"
        if (voiceConversationEnabled) {
            voiceConversationAwaitingReply = true
            mainHandler.removeCallbacks(voiceConversationRestart)
            runCatching { voiceConversationRecognizer?.cancel() }
        }
        applyConversationMood(text)
        val historySnapshot = conversationHistory.toList()
        send.isEnabled = false
        output.text = "Обрабатываю запрос…"
        val accepted = runtimeWorkloads.submitInteractive {
            val result = runCatching {
                // Local-first is a hard requirement: chat context is assembled from
                // on-device SQLite only and inference never calls a remote endpoint.
                val context = buildMemoryContext(text)
                val conversation = ConversationPrompt.compose(historySnapshot, text)
                val prompt = if (context.isBlank()) conversation else
                    "Релевантные заметки из памяти AutoMindAI (используй только если относятся к запросу):\n" +
                        context + "\n\n" + conversation

                // Strict on-device inference. Never fall back to a server or cloud.
                val embeddedText = localModelExecutor.submit<String?> {
                    embeddedModelManager.generateOrNull(prompt)
                }.get()
                if (embeddedText.isNullOrBlank()) {
                    throw IllegalStateException(
                        "Локальная модель Qwen3 не установлена или запуск запрещён профилем устройства. " +
                            "Откройте «Подключения и настройки» и установите Qwen3 0.6B (около 640 МБ). " +
                            "Для загрузки требуется Wi-Fi и примерно 1,4 ГБ свободного места."
                    )
                }
                com.automindai.ai.ChatReply(embeddedText, "Локальная Qwen3 0.6B · устройство")
            }
            runOnUiThread {
                send.isEnabled = true
                result.onSuccess { reply ->
                    conversationHistory += ConversationTurn(text, reply.text)
                    while (conversationHistory.size > ConversationPrompt.MAX_HISTORY_TURNS) {
                        conversationHistory.removeAt(0)
                    }
                    runCatching { settings.saveConversationHistory(conversationHistory) }
                        .onFailure {
                            android.util.Log.w(
                                "AutoMindAI",
                                "Could not persist encrypted chat context",
                                it
                            )
                        }
                    // Persist each successful exchange in the app-private SQLite
                    // knowledge store so later local prompts can retrieve it offline.
                    runCatching {
                        val app = application as AutoMindAIApplication
                        val title = "Диалог: ${text.replace(Regex("\\s+"), " ").take(96)}"
                        val body = "Пользователь: $text\nAutoMindAI: ${reply.text}"
                        app.knowledgeNoteStore.save(title.take(120), body.take(20_000))
                    }.onFailure {
                        android.util.Log.w("AutoMindAI", "Could not persist local conversation memory", it)
                    }
                }
                output.text = result.fold(
                    { "Модель: ${it.backend}\n\n${it.text}" },
                    { error ->
                        "Локальный ИИ не ответил.\n\n" +
                            (embeddedModelManager.lastFailureReason()
                                ?: error.message ?: error.javaClass.simpleName) + "\n\n" +
                            "Никакой сервер не использовался. Откройте статус локальной Qwen3 ниже и раздел «Подключения и настройки» для проверки установки."
                    }
                )
                result.onFailure {
                    localModelStatusView?.text = "Локальная Qwen3: ${embeddedModelManager.lastFailureReason() ?: "ошибка без подробностей"}"
                }
                result.onSuccess {
                    localModelStatusView?.text = "Локальная Qwen3: ответ успешно сгенерирован на телефоне."
                }
                result.fold(
                    { reply -> speak(reply.text) },
                    {
                        setAvatarSubsystemError("Аватар доступен; модель ИИ не ответила.")
                        onVoiceAssistantPlaybackFinished()
                    }
                )
            }
        }
        if (!accepted) {
            send.isEnabled = true
            output.text = "Очередь задач занята. Повторите запрос позже."
            onVoiceAssistantPlaybackFinished()
        }
    }

    /**
     * SQLite is the only memory source used by the local chat. No network calls.
     */
    private fun buildMemoryContext(query: String): String {
        val app = application as? AutoMindAIApplication ?: return ""
        val localNotes = runCatching {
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
        val localContext = localNotes.map {
            "[Локальная заметка] ${it.title}: ${it.body.take(1_200)}"
        }
        return localContext.distinct().take(8).joinToString("\n").take(8_000)
    }

    /** Estimate conversational tone locally; publish only bounded presentation hints to the authenticated relay. */
    private fun applyConversationMood(userText: String) {
        val state = moodAnalyzer.update(userText)
        lastMoodState = state
        if (::emotionStatus.isInitialized) {
            emotionStatus.text = getString(R.string.mood_status_local, state.dominant())
        }
        publishAvatarState("thinking")
    }

    private fun avatar2DModeName(): String = when (avatarPortraitView?.style) {
        AvatarPortraitView.Style.EXPRESSIVE -> "2D живая мимика"
        AvatarPortraitView.Style.TECH -> "2D GIF"
        else -> "2D фото"
    }

    private fun avatarModeDescription(): String {
        if (activeAvatar3D && avatar3DReady) {
            val model = avatar3DRequestedAsset?.substringAfterLast('/') ?: "MHR"
            return "3D MHR активен • $model • 126 костей • jaw shape_69"
        }
        val mode = avatar2DModeName()
        if (avatar3DLoadError.isNotBlank()) {
            return mode + " активно • 3D MHR недоступен: " + avatar3DLoadError.take(120)
        }
        if (avatar3DReady && manualAvatar3D == false) {
            return mode + " выбрано вручную • 3D MHR готов к включению"
        }
        return mode + " активно • проверка возможностей Filament/MHR для 3D"
    }

    private fun applyAvatarPresentationMode(profile: AndroidRuntimeProfile) {
        latestAvatarProfile = profile
        val hardwareAllows3D = profile.avatarMode == AndroidAvatarMode.THREE_DIMENSIONAL
        val desired3D = manualAvatar3D ?: hardwareAllows3D
        val use3D = hardwareAllows3D && avatar3DReady && desired3D
        activeAvatar3D = use3D
        // Honour the same runtime power/thermal policy in both renderers.
        mhrAvatar3DView?.setReducedFrameRate(profile.reduceAnimationRate)
        avatarPortraitView?.setReducedAnimationRate(profile.reduceAnimationRate)
        mhrAvatar3DView?.setRenderingEnabled(use3D)
        avatarPortraitView?.visibility = if (use3D) View.INVISIBLE else View.VISIBLE
        avatar2DAnimationButton?.visibility = if (use3D) View.GONE else View.VISIBLE
        avatarModeButton?.text = if (use3D) {
            "Аватар: 3D MHR (нажмите для 2D)"
        } else if (hardwareAllows3D && avatar3DReady) {
            "Аватар: " + avatar2DModeName() + " (нажмите для 3D)"
        } else {
            "Аватар: " + avatar2DModeName()
        }
        avatarPresentationStatus?.text = avatarModeDescription()
    }

    private fun setAvatarSubsystemError(message: String) {
        publishAvatarState("idle")
        avatarPresentationStatus?.text = message.take(160)
    }

    private fun buildAvatarFaceState(activity: String): AvatarPresentationState =
        AvatarPresentationState.fromEmotion(
            activity = activity,
            joy = lastMoodState.joy,
            sadness = lastMoodState.sadness,
            surprise = lastMoodState.surprise,
            empathy = lastMoodState.empathy,
            interest = lastMoodState.interest,
            fatigue = lastMoodState.fatigue,
            motivation = lastMoodState.motivation,
            curiosity = lastMoodState.curiosity,
            // Idle leaves gaze unspecified for natural micro-saccades. Listening and
            // speaking deliberately keep eye contact; thinking uses a bounded offset.
            gazeX = if (activity == "thinking") -0.16f else 0f,
            gazeY = if (activity == "thinking") -0.10f else 0f,
            gazeExplicit = activity == "listening" || activity == "thinking" || activity == "speaking",
            mouthOpen = if (activity == "speaking" && avatarSpeechEnvelopeAvailable) {
                avatarSpeechMouthOpen
            } else 0f,
            speechEnvelopeAvailable = activity == "speaking" && avatarSpeechEnvelopeAvailable,
            viseme = if (activity == "speaking" && !avatarSpeechEnvelopeAvailable) {
                avatarSpeechViseme
            } else "rest"
        )

    /** Refreshes local 2D/3D views only; audio-rate updates must not flood the relay. */
    private fun refreshAvatarFacePresentation() {
        val faceState = buildAvatarFaceState(avatarActivityState)
        avatarPortraitView?.setPresentationState(faceState)
        mhrAvatar3DView?.setPresentationState(faceState)
    }

    private fun setAvatarSpeechEnvelopeAvailable(available: Boolean) {
        avatarSpeechEnvelopeAvailable = available
        if (!available) avatarSpeechMouthOpen = 0f
        else avatarSpeechViseme = "rest"
        refreshAvatarFacePresentation()
        if (avatarActivityState == "speaking") {
            avatarPresentationStatus?.text = if (available) {
                "Аватар: движение рта по RMS текущего PCM-аудио; фонемная viseme-синхронизация не подключена"
            } else {
                "Аватар: приблизительная анимация речи; источник PCM-амплитуды недоступен"
            }
        }
    }

    /** Apply the latest Android TTS text range as a coarse local viseme hint. */
    private fun updateAvatarSpeechViseme(fragment: String) {
        if (avatarSpeechEnvelopeAvailable) return
        avatarSpeechViseme = RussianTextVisemeMapper.fromTextRange(fragment)
        if (avatarActivityState == "speaking") refreshAvatarFacePresentation()
    }

    private fun updateAvatarSpeechAmplitude(value: Float) {
        if (avatarActivityState != "speaking") return
        avatarSpeechMouthOpen = if (value.isFinite()) value.coerceIn(0f, 1f) else 0f
        refreshAvatarFacePresentation()
    }

    private fun publishAvatarState(activity: String) {
        val safeActivity = AvatarPortraitMotion.normalizeActivity(activity)
        avatarActivityState = safeActivity
        if (safeActivity != "speaking") {
            avatarSpeechEnvelopeAvailable = false
            avatarSpeechMouthOpen = 0f
            avatarSpeechViseme = "rest"
        }
        refreshAvatarFacePresentation()
        val mode = if (activeAvatar3D) "3D MHR" else avatar2DModeName()
        avatarPresentationStatus?.text = when (safeActivity) {
            "speaking" -> when {
                avatarSpeechEnvelopeAvailable ->
                    "$mode: движение рта по PCM-аудио; без точной фонемной синхронизации"
                avatarSpeechViseme != "rest" ->
                    "$mode: приблизительные viseme по текстовым диапазонам Android TTS"
                else -> "$mode: приблизительная анимация рта; аудио-envelope недоступен"
            }
            "listening" -> "$mode • слушаю"
            "thinking" -> "$mode • анализирую запрос"
            "interrupted" -> "$mode • речь прервана"
            "error" -> "$mode • ошибка взаимодействия"
            else -> avatarModeDescription()
        }
        avatarRelay.sendState(safeActivity, lastMoodState)
        if (::federation.isInitialized) {
            federation.sendToConfiguredTarget(
                DeviceFederationModule.AVATAR,
                "avatar.state",
                JSONObject().put("state", activity.take(32))
                    .put("emotion", lastMoodState.dominant().take(32))
                    .put("updated_at", System.currentTimeMillis())
            )
        }
    }

    /**
     * Handles an authenticated peer inference request using only the admitted
     * on-device GGUF runtime. It never silently falls back to a cloud provider.
     * Request payload: request_id, prompt, optional max_tokens (1..256).
     */
    private fun handleFederatedModelRequest(event: DeviceEnvelope) {
        val requestId = event.payload.optString("request_id").take(128)
        val prompt = event.payload.optString("prompt").trim()
        val requestedTokens = event.payload.optInt("max_tokens", 128)
        if (requestId.isBlank() || prompt.isBlank() || prompt.length > 12_000 ||
            requestedTokens !in 1..256) {
            federation.send(
                DeviceFederationModule.MODEL,
                event.sourceDeviceId,
                "model.infer.response",
                JSONObject()
                    .put("request_id", requestId)
                    .put("status", "rejected")
                    .put("error", "Invalid inference request")
            )
            return
        }
        try {
            localModelExecutor.execute {
                val answer = embeddedModelManager.generateOrNull(prompt, requestedTokens)
                val response = if (answer.isNullOrBlank()) {
                    JSONObject()
                        .put("request_id", requestId)
                        .put("status", "unavailable")
                        .put("error", "On-device inference is not admitted or the local model is unavailable")
                } else {
                    JSONObject()
                        .put("request_id", requestId)
                        .put("status", "ok")
                        .put("text", answer.take(16_000))
                        .put("model", "local-gguf")
                }
                federation.send(
                    DeviceFederationModule.MODEL,
                    event.sourceDeviceId,
                    "model.infer.response",
                    response
                )
            }
        } catch (_: RejectedExecutionException) {
            federation.send(
                DeviceFederationModule.MODEL,
                event.sourceDeviceId,
                "model.infer.response",
                JSONObject()
                    .put("request_id", requestId)
                    .put("status", "busy")
                    .put("error", "Local inference queue is busy")
            )
        }
    }

    private fun publishFederatedVoiceEvent(type: String, turnId: String) {
        if (!::federation.isInitialized) return
        federation.sendToConfiguredTarget(
            DeviceFederationModule.VOICE,
            type,
            JSONObject().put("turn_id", turnId.take(128)).put("timestamp", System.currentTimeMillis())
        )
    }

    private fun connectAvatarRelay() {
        val endpoint = avatarRelayEndpoint.text.toString().trim()
        val enteredToken = avatarRelayToken.text.toString()
        val token = if (enteredToken.isNotBlank()) enteredToken else
            runCatching { settings.readAvatarRelayToken() }.getOrDefault("")
        if (token.isBlank()) {
            output.text = getString(R.string.main_activity_35)
            return
        }
        if (!AvatarRelayClient.isValidBearerToken(token)) {
            output.text = getString(R.string.main_activity_34)
            return
        }
        if (enteredToken.isNotBlank()) {
            runCatching { settings.saveAvatarRelayToken(enteredToken) }
                .onFailure { output.text = getString(R.string.main_activity_33); return }
            avatarRelayToken.text.clear()
        }
        avatarRelay.connect(endpoint, token)
    }

    private fun connectToServer() {
        val endpoint = wsEndpoint.text.toString().trim()
        // Validate the entire URI before requesting credentials. A "wss://" prefix
        // alone does not establish a usable secure endpoint (host/path may be absent).
        val validationError = validateWebSocketEndpoint(endpoint)
        if (validationError != null) {
            output.text = if (validationError.startsWith("Разрешены только")) {
                getString(R.string.main_activity_32)
            } else {
                getString(R.string.main_activity_58, validationError)
            }
            return
        }
        val enteredToken = wsToken.text.toString().trim()
        val token = enteredToken.ifBlank {
            runCatching { settings.readChatWebSocketToken() }.getOrDefault("")
        }
        if (!ChatSocketClient.isValidBearerToken(token)) {
            output.text = "Введите bearer-токен WebSocket длиной 20–8192 допустимых символов."
            return
        }
        if (enteredToken.isNotBlank()) {
            runCatching { settings.saveChatWebSocketToken(token) }
                .onFailure { output.text = "Не удалось сохранить токен WebSocket в Android Keystore."; return }
            wsToken.text.clear()
        }
        socket.connect(endpoint, token)
    }

    private fun sendToSocket() {
        val text = wsMessage.text.toString().trim()
        if (text.isEmpty()) {
            output.text = getString(R.string.main_activity_31)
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

    private fun toggleFasterWhisperCapture(button: Button) {
        if (speechCaptureActive.get()) {
            speechCapture.stop()
            button.isEnabled = false
            output.text = "Завершение записи…"
            return
        }
        if (foregroundMicHandoffPending) {
            output.text = "Ожидаю завершения переключения микрофона."
            return
        }
        if (BackgroundVoiceConversationService.isRunning(this)) {
            stopBackgroundVoiceForForegroundInput {
                fasterWhisperButton?.let(::toggleFasterWhisperCapture)
            }
            return
        }
        if (!canAcquireMicrophone()) return
        val endpoint = speechGatewayUrl.text.toString().trim().ifBlank { settings.readSpeechGatewayUrl() }
        val token = speechGatewayToken.text.toString().ifBlank {
            runCatching { settings.readSpeechGatewayToken() }.getOrDefault("")
        }
        val validation = SpeechEngineGateway.validateBaseUrl(endpoint)
        if (validation != null || token.isBlank()) {
            output.text = validation ?: "Сначала сохраните bearer token Faster-Whisper в настройках."
            return
        }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), FASTER_WHISPER_PERMISSION_REQUEST)
            return
        }
        val audio = ByteArrayOutputStream(AndroidPcmAudioRecorder.MAX_AUDIO_BYTES)
        if (!speechCaptureActive.compareAndSet(false, true)) return
        button.text = "Остановить запись"
        output.text = getString(R.string.main_activity_30)
        publishAvatarState("listening")
        val started = speechCapture.start(
            onChunk = { chunk -> audio.write(chunk) },
            onComplete = { totalBytes ->
                speechCaptureActive.set(false)
                val pcm = audio.toByteArray()
                mainHandler.post { button.text = getString(R.string.main_activity_18); button.isEnabled = true; output.text = getString(R.string.sending_audio) }
                try {
                    speechNetworkExecutor.execute {
                        val result = runCatching { SpeechEngineGateway(endpoint, token).use { it.transcribePcm16(pcm) } }
                        pcm.fill(0)
                        mainHandler.post {
                            publishAvatarState("idle")
                            result.fold(
                                { transcript ->
                                    message.setText(transcript)
                                    val durationSeconds = totalBytes / 32_000.0
                                    output.text = getString(R.string.speech_gateway_transcript_review, durationSeconds)
                                    publishAvatarState("idle")
                                },
                                { error -> output.text = getString(R.string.main_activity_29, error.message ?: error.javaClass.simpleName) }
                            )
                        }
                    }
                } catch (_: RejectedExecutionException) {
                    pcm.fill(0)
                    mainHandler.post { output.text = "Очередь распознавания занята."; publishAvatarState("idle") }
                }
            },
            onCancelled = {
                speechCaptureActive.set(false)
                mainHandler.post { button.text = getString(R.string.main_activity_18); button.isEnabled = true; output.text = "Запись отменена."; publishAvatarState("idle") }
            },
            onError = { error ->
                speechCaptureActive.set(false)
                mainHandler.post {
                    button.text = getString(R.string.main_activity_18)
                    button.isEnabled = true
                    output.text = error
                    setAvatarSubsystemError("Портрет работает; ошибка распознавания речи.")
                }
            }
        )
        if (!started) {
            speechCaptureActive.set(false)
            button.text = getString(R.string.main_activity_18)
            button.isEnabled = true
            output.text = "Не удалось запустить запись микрофона."
        }
    }

    private fun startSpeechInput() {
        if (foregroundMicHandoffPending) {
            output.text = "Ожидаю завершения переключения микрофона."
            return
        }
        if (BackgroundVoiceConversationService.isRunning(this)) {
            stopBackgroundVoiceForForegroundInput { startSpeechInput() }
            return
        }
        if (!canAcquireMicrophone()) return
        if (!LocalSpeechRecognition.isAvailable(this)) {
            output.text = getString(R.string.voice_recognition_service_not_installed)
            return
        }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), AUDIO_PERMISSION_REQUEST)
            return
        }
        publishAvatarState("listening")
        runCatching {
            singleShotRecognizer?.destroy()
            singleShotRecognizer = LocalSpeechRecognition.create(this)
                ?: error("Локальный распознаватель речи недоступен")
            singleShotRecognizer?.setRecognitionListener(object : RecognitionListener {
                override fun onReadyForSpeech(params: Bundle?) { output.text = "Говорите. Распознавание выполняется на устройстве." }
                override fun onBeginningOfSpeech() { output.text = "Слушаю…" }
                override fun onRmsChanged(rmsdB: Float) = Unit
                override fun onBufferReceived(buffer: ByteArray?) = Unit
                override fun onEndOfSpeech() { output.text = "Обрабатываю речь локально…" }
                override fun onError(error: Int) {
                    singleShotRecognizer?.destroy()
                    singleShotRecognizer = null
                    output.text = "Локальное распознавание не выполнено (код $error). Проверьте офлайн-пакет русского языка Android."
                    publishAvatarState("idle")
                }
                override fun onResults(results: Bundle?) {
                    val recognized = results?.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION)?.firstOrNull().orEmpty()
                    singleShotRecognizer?.destroy()
                    singleShotRecognizer = null
                    if (recognized.isNotBlank()) {
                        message.setText(recognized.take(ConversationPrompt.MAX_CURRENT_TEXT_CHARS))
                        output.text = "Речь распознана локально. Проверьте текст и нажмите «Отправить»."
                    } else output.text = "Локальный распознаватель не вернул текст."
                    publishAvatarState("idle")
                }
                override fun onPartialResults(partialResults: Bundle?) = Unit
                override fun onEvent(eventType: Int, params: Bundle?) = Unit
            })
            val intent = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
                putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
                putExtra(RecognizerIntent.EXTRA_LANGUAGE, "ru-RU")
                putExtra(RecognizerIntent.EXTRA_LANGUAGE_PREFERENCE, "ru-RU")
                putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1)
                putExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE, true)
                putExtra(RecognizerIntent.EXTRA_PROMPT, "Говорите")
            }
            singleShotRecognizer?.startListening(intent)
        }.onFailure {
            singleShotRecognizer?.destroy()
            singleShotRecognizer = null
            output.text = "Не удалось запустить локальное распознавание: ${it.message}"
            publishAvatarState("idle")
        }
    }

    /**
     * Serializes microphone ownership: foreground input starts only after the
     * service confirms AudioRecord.release(), not merely after ACTION_STOP.
     */
    private fun stopBackgroundVoiceForForegroundInput(onStopped: () -> Unit) {
        if (foregroundMicHandoffPending) {
            output.text = "Ожидаю завершения предыдущего переключения микрофона."
            return
        }
        if (!BackgroundVoiceConversationService.isRunning(this)) {
            onStopped()
            return
        }

        foregroundMicHandoffPending = true
        ProcessMicrophoneReleaseGate.beginRelease()
        val receiver = object : ResultReceiver(mainHandler) {
            override fun onReceiveResult(resultCode: Int, resultData: Bundle?) {
                if (!foregroundMicHandoffPending) return
                foregroundMicHandoffPending = false
                // Update the process-scoped gate before checking this Activity's
                // lifecycle. The ResultReceiver may arrive after Activity teardown;
                // a successful release must still reopen the gate for its successor.
                val microphoneReleased =
                    resultCode == BackgroundVoiceConversationService.RESULT_MICROPHONE_RELEASED
                if (microphoneReleased) {
                    ProcessMicrophoneReleaseGate.confirmRelease()
                } else {
                    ProcessMicrophoneReleaseGate.block()
                }
                if (isFinishing || isDestroyed) return
                backgroundVoiceButton?.text = "Запустить фоновый голосовой режим"
                if (microphoneReleased) {
                    onStopped()
                } else {
                    output.text = getString(R.string.main_activity_28)
                }
            }
        }
        try {
            startService(
                Intent(this, BackgroundVoiceConversationService::class.java)
                    .setAction(BackgroundVoiceConversationService.ACTION_STOP)
                    .putExtra(BackgroundVoiceConversationService.EXTRA_STOP_RECEIVER, receiver)
            )
            output.text = "Останавливаю фоновый микрофон перед переключением…"
            mainHandler.postDelayed({
                if (foregroundMicHandoffPending && !isFinishing && !isDestroyed) {
                    ProcessMicrophoneReleaseGate.block()
                    output.text = "Фоновый сервис ещё не подтвердил освобождение микрофона. Новый захват не запускаю."
                }
            }, 4_000L)
        } catch (error: RuntimeException) {
            foregroundMicHandoffPending = false
            ProcessMicrophoneReleaseGate.block()
            output.text = getString(R.string.main_activity_27, (error.message ?: error.javaClass.simpleName))
        }
    }

    private fun toggleBackgroundVoice() {
        if (foregroundMicHandoffPending) {
            output.text = "Ожидаю завершения переключения микрофона."
            return
        }
        if (BackgroundVoiceConversationService.isRunning(this)) {
            stopBackgroundVoiceForForegroundInput {
                output.text = "Фоновый голосовой режим остановлен."
            }
            return
        }
        if (voiceConversationEnabled || voiceConversationStartPending) {
            stopVoiceConversation { beginBackgroundVoiceAfterForegroundStop() }
            return
        }
        beginBackgroundVoiceAfterForegroundStop()
    }

    private fun beginBackgroundVoiceAfterForegroundStop() {
        if (!canAcquireMicrophone()) return
        if (foregroundMicHandoffPending) {
            output.text = "Ожидаю освобождения микрофона перед запуском фонового режима."
            return
        }
        if (speechCapture.isRecording()) {
            output.text = getString(R.string.main_activity_26)
            return
        }
        backgroundVoiceStartPending = true
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), AUDIO_PERMISSION_REQUEST)
            return
        }
        requestBackgroundVoiceNotificationPermissionThenStart()
    }

    private fun requestBackgroundVoiceNotificationPermissionThenStart() {
        if (!canAcquireMicrophone()) {
            backgroundVoiceStartPending = false
            return
        }
        if (Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(
                arrayOf(Manifest.permission.POST_NOTIFICATIONS),
                BACKGROUND_VOICE_NOTIFICATION_PERMISSION_REQUEST
            )
            return
        }

        val cloudEndpoint = runCatching { settings.readChatBaseUrl() }.getOrDefault("")
        val cloudName = runCatching { settings.readChatModel() }.getOrDefault("")
        val cloudKey = runCatching { settings.readApiKey() }.getOrDefault("")
        val localEndpoint = runCatching { settings.readLocalChatBaseUrl() }.getOrDefault("")
        val localName = runCatching { settings.readLocalChatModel() }.getOrDefault("")
        val gatewayEndpoint = runCatching { settings.readChatGatewayUrl() }.getOrDefault("")
        val gatewayToken = runCatching { settings.readChatGatewayToken() }.getOrDefault("")
        val localModelAvailable = embeddedModelManager.isLocalInferenceAvailable()
        if (!BackgroundVoiceProviderPolicy.hasConfiguredProvider(
                cloudEndpoint, cloudName, cloudKey, localEndpoint, localName, gatewayEndpoint, gatewayToken,
                embeddedLocalModelAvailable = localModelAvailable
            )) {
            backgroundVoiceStartPending = false
            output.text = getString(R.string.main_activity_25)
            return
        }

        backgroundVoiceStartPending = false
        try {
            startForegroundService(
                Intent(this, BackgroundVoiceConversationService::class.java)
                    .setAction(BackgroundVoiceConversationService.ACTION_START)
            )
            backgroundVoiceButton?.text = "Остановить фоновый голосовой режим"
            output.text = "Запускаю фоновый голосовой режим. Управление будет доступно в системном уведомлении."
            mainHandler.postDelayed({
                if (!isFinishing && !isDestroyed &&
                    !BackgroundVoiceConversationService.isRunning(this)) {
                    backgroundVoiceButton?.text = "Запустить фоновый голосовой режим"
                    output.text = BackgroundVoiceConversationService.lastStatus(this).ifBlank {
                        "Фоновый голосовой сервис не запустился. Проверьте системные разрешения и Speech Gateway."
                    }
                }
            }, 1_500L)
        } catch (error: SecurityException) {
            backgroundVoiceStartPending = false
            backgroundVoiceButton?.text = "Запустить фоновый голосовой режим"
            output.text = getString(R.string.main_activity_24, (error.message ?: getString(R.string.main_activity_23)))
        } catch (error: RuntimeException) {
            backgroundVoiceStartPending = false
            backgroundVoiceButton?.text = "Запустить фоновый голосовой режим"
            output.text = getString(R.string.main_activity_22, (error.message ?: error.javaClass.simpleName))
        }
    }

    private fun toggleVoiceConversation(button: Button) {
        if (voiceConversationEnabled || voiceConversationStartPending) {
            stopVoiceConversation()
            return
        }
        if (foregroundMicHandoffPending) {
            output.text = "Ожидаю завершения переключения микрофона."
            return
        }
        if (BackgroundVoiceConversationService.isRunning(this)) {
            stopBackgroundVoiceForForegroundInput { toggleVoiceConversation(button) }
            return
        }
        if (!canAcquireMicrophone()) return
        voiceConversationButton = button
        if (!LocalSpeechRecognition.isAvailable(this)) {
            output.text = getString(R.string.voice_recognition_service_not_installed)
            return
        }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            voiceConversationStartPending = true
            requestPermissions(arrayOf(Manifest.permission.RECORD_AUDIO), AUDIO_PERMISSION_REQUEST)
            return
        }
        beginVoiceConversation()
    }

    private fun beginVoiceConversation() {
        voiceConversationStartPending = false
        if (!canAcquireMicrophone()) return
        if (!LocalSpeechRecognition.isAvailable(this)) {
            output.text = getString(R.string.voice_recognizer_unavailable)
            stopVoiceConversation()
            return
        }
        voiceConversationEnabled = true
        voiceConversationAwaitingReply = false
        voiceConversationFailures = 0
        voiceConversationButton?.text = "Остановить голосовой разговор"
        runCatching {
            voiceConversationRecognizer?.destroy()
            voiceConversationRecognizer = (LocalSpeechRecognition.create(this)
                ?: error("Локальный распознаватель речи недоступен" )).also {
                it.setRecognitionListener(voiceRecognitionListener)
            }
        }.onFailure {
            output.text = getString(R.string.voice_create_recognizer_failed, it.message ?: getString(R.string.android_error_fallback))
            stopVoiceConversation()
            return
        }
        output.text = getString(R.string.voice_conversation_enabled)
        scheduleVoiceRecognitionRestart(150L)
    }

    private fun startVoiceRecognitionCycle() {
        if (!voiceConversationEnabled || voiceConversationAwaitingReply || isFinishing || isDestroyed) return
        if (!canAcquireMicrophone()) {
            stopVoiceConversation()
            return
        }
        if (checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED) {
            output.text = "Разрешение на микрофон отозвано. Голосовой разговор остановлен."
            stopVoiceConversation()
            return
        }
        val recognizer = voiceConversationRecognizer ?: run {
            output.text = "Голосовой распознаватель не создан. Запустите разговор снова."
            stopVoiceConversation()
            return
        }
        val intent = Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH).apply {
            putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM)
            putExtra(RecognizerIntent.EXTRA_LANGUAGE, "ru-RU")
            putExtra(RecognizerIntent.EXTRA_LANGUAGE_PREFERENCE, "ru-RU")
            putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1)
            putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, false)
            putExtra(RecognizerIntent.EXTRA_PROMPT, "Говорите")
            putExtra(RecognizerIntent.EXTRA_PREFER_OFFLINE, true)
        }
        voiceConversationAwaitingReply = false
        runCatching {
            voiceConversationRecognizerSessionActive = true
            recognizer.startListening(intent)
        }.onFailure {
            voiceConversationRecognizerSessionActive = false
            output.text = getString(R.string.voice_start_listening_failed, it.message ?: getString(R.string.android_error_fallback))
            scheduleVoiceRecognitionRestart(1_000L)
        }
    }

    private fun scheduleVoiceRecognitionRestart(delayMs: Long) {
        if (!voiceConversationEnabled || voiceConversationAwaitingReply) return
        mainHandler.removeCallbacks(voiceConversationRestart)
        mainHandler.postDelayed(voiceConversationRestart, delayMs.coerceIn(150L, 5_000L))
    }

    private fun onVoiceAssistantPlaybackFinished() {
        if (!voiceConversationEnabled) return
        voiceConversationAwaitingReply = false
        scheduleVoiceRecognitionRestart(650L)
    }

    /** Complete the avatar/audio turn on both normal TTS completion and TTS errors. */
    private fun finishAssistantSpeechTurn() {
        activeAvatarTurn.getAndSet(null)?.let {
            avatarRelay.sendSpeechEnded(it)
            publishFederatedVoiceEvent("speech.ended", it)
        }
        pendingAvatarTurn.set(null)
        publishAvatarState("idle")
        onVoiceAssistantPlaybackFinished()
    }

    private fun canAcquireMicrophone(): Boolean {
        if (!ProcessMicrophoneReleaseGate.isBlocked()) return true
        if (::output.isInitialized && !isFinishing && !isDestroyed) {
            output.text = getString(R.string.main_activity_21)
        }
        return false
    }

    private fun stopVoiceConversation(onMicrophoneReleased: () -> Unit = {}) {
        if (voiceStopBarrier != null) {
            voiceStopCallbacks += onMicrophoneReleased
            return
        }

        voiceConversationEnabled = false
        voiceConversationStartPending = false
        voiceConversationAwaitingReply = false
        mainHandler.removeCallbacks(voiceConversationRestart)

        // Android's SpeechRecognizer.cancel() is asynchronous. A live session
        // must report onError/onResults before another microphone owner starts.
        val waitForRecognizer = voiceConversationRecognizer != null &&
            voiceConversationRecognizerSessionActive
        val barrier = MicrophoneReleaseBarrier(
            expectsSpeechRecognizer = waitForRecognizer,
            expectsAudioRecord = speechCapture.isRecording()
        )
        voiceStopBarrier = barrier
        ProcessMicrophoneReleaseGate.beginRelease()
        voiceStopCallbacks += onMicrophoneReleased
        foregroundMicHandoffPending = true

        if (waitForRecognizer) {
            mainHandler.postDelayed(voiceRecognizerReleaseTimeout, VOICE_RECOGNIZER_RELEASE_TIMEOUT_MS)
            runCatching { voiceConversationRecognizer?.cancel() }.onFailure {
                runCatching { voiceConversationRecognizer?.destroy() }
                voiceConversationRecognizer = null
                voiceConversationRecognizerSessionActive = false
                barrier.markSpeechRecognizerReleaseUnconfirmed()
            }
        } else {
            runCatching { voiceConversationRecognizer?.destroy() }
            voiceConversationRecognizer = null
            voiceConversationRecognizerSessionActive = false
        }

        voiceConversationButton?.text = "Начать голосовой разговор"
        runCatching { voiceOutput.stop() }
        if (::emotionStatus.isInitialized) publishAvatarState("idle")
        if (::output.isInitialized && !isFinishing) output.text = "Голосовой разговор остановлен."

        // The PCM recorder acknowledges cancellation only after AudioRecord.release().
        speechCapture.cancel {
            mainHandler.post {
                barrier.markAudioRecordReleased()
                finishVoiceStopIfReady()
            }
        }
    }

    private fun acknowledgeVoiceRecognizerStopped() {
        val barrier = voiceStopBarrier ?: return
        if (barrier.isSpeechRecognizerReleased()) return
        mainHandler.removeCallbacks(voiceRecognizerReleaseTimeout)
        runCatching { voiceConversationRecognizer?.destroy() }
        voiceConversationRecognizer = null
        voiceConversationRecognizerSessionActive = false
        barrier.markSpeechRecognizerReleased()
        finishVoiceStopIfReady()
    }

    private fun finishVoiceStopIfReady() {
        val barrier = voiceStopBarrier ?: return
        if (!barrier.isReady()) return

        mainHandler.removeCallbacks(voiceRecognizerReleaseTimeout)
        val confirmed = barrier.isReleaseConfirmed()
        voiceStopBarrier = null
        foregroundMicHandoffPending = false
        val callbacks = voiceStopCallbacks.toList()
        voiceStopCallbacks.clear()

        if (!confirmed) {
            ProcessMicrophoneReleaseGate.block()
            if (!isFinishing && !isDestroyed) {
                output.text = getString(R.string.main_activity_20)
            }
            return
        }
        ProcessMicrophoneReleaseGate.confirmRelease()
        if (!isFinishing && !isDestroyed) {
            callbacks.forEach { callback -> runCatching { callback() } }
        }
    }

    override fun onRequestPermissionsResult(
        requestCode: Int, permissions: Array<out String>, grantResults: IntArray
    ) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == AUDIO_PERMISSION_REQUEST) {
            if (grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {
                if (backgroundVoiceStartPending) requestBackgroundVoiceNotificationPermissionThenStart()
                else if (voiceConversationStartPending) beginVoiceConversation()
                else startSpeechInput()
            } else {
                backgroundVoiceStartPending = false
                voiceConversationStartPending = false
                output.text = "Разрешение на микрофон не предоставлено."
            }
        } else if (requestCode == BACKGROUND_VOICE_NOTIFICATION_PERMISSION_REQUEST) {
            if (grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {
                requestBackgroundVoiceNotificationPermissionThenStart()
            } else {
                backgroundVoiceStartPending = false
                output.text = "Разрешение на уведомления не предоставлено. Фоновый голос не запущен."
            }
        } else if (requestCode == FASTER_WHISPER_PERMISSION_REQUEST &&
            grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) {
            fasterWhisperButton?.let { toggleFasterWhisperCapture(it) }
        }
    }

    @Deprecated("Deprecated Android callback retained for API 26 compatibility")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        super.onActivityResult(requestCode, resultCode, data)
        if (requestCode == SPEECH_REQUEST && resultCode == RESULT_OK) {
            val recognized = data?.getStringArrayListExtra(RecognizerIntent.EXTRA_RESULTS)?.firstOrNull()
            if (!recognized.isNullOrBlank()) {
                message.setText(recognized.take(ConversationPrompt.MAX_CURRENT_TEXT_CHARS))
                output.text = "Речь распознана. Проверьте текст и нажмите «Отправить»."
            }
            publishAvatarState("idle")
        } else if (requestCode == SPEECH_REQUEST) {
            publishAvatarState("idle")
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
        if (!ttsReady) {
            offlineVoiceStatusView?.text = getString(R.string.voice_tts_not_ready)
            return
        }
        val language = engine.setLanguage(Locale.Builder().setLanguage("ru").setRegion("RU").build())
        if (language == TextToSpeech.LANG_MISSING_DATA || language == TextToSpeech.LANG_NOT_SUPPORTED) {
            ttsReady = false
            offlineVoiceStatusView?.text = getString(R.string.main_activity_19)
            return
        }
        voiceOutput.prepare(engine)
    }

    private fun speak(text: String) {
        avatarSpeechViseme = "rest"
        if (text.isBlank()) {
            onVoiceAssistantPlaybackFinished()
            return
        }
        if (voiceConversationEnabled) {
            voiceConversationAwaitingReply = true
            mainHandler.removeCallbacks(voiceConversationRestart)
            runCatching { voiceConversationRecognizer?.cancel() }
        }
        // The foreground chat must speak without network access. The optional
        // Speech Gateway is deliberately not consulted on this path: even a
        // saved remote URL/token must never delay local Android TTS.
        if (ttsReady && tts != null && voiceOutput.isOfflineVoiceReady()) {
            voiceOutput.speak(text)
            return
        }

        val status = getString(R.string.voice_tts_not_ready)
        offlineVoiceStatusView?.text = if (!ttsReady || tts == null) {
            status
        } else {
            status + " " + voiceOutput.offlineVoiceDescription()
        }
        onVoiceAssistantPlaybackFinished()
    }

    private fun updateHardwareInfo(
        hardware: AndroidHardwareSnapshot,
        profile: AndroidRuntimeProfile
    ) {
        latestAvatarProfile = profile
        val severeThermal = hardware.thermalState == AndroidHardwareCollector.THERMAL_HOT ||
            hardware.thermalState == AndroidHardwareCollector.THERMAL_CRITICAL
        val canAttempt3D = hardware.graphicsApiAvailable &&
            profile.tier != com.automindai.runtime.AndroidPerformanceTier.MINIMAL &&
            !severeThermal
        if (canAttempt3D) {
            // LOD3 is the lowest exported tier that preserves the sculpted
            // facial contours. Do not select the ultra-coarse LOD6 as a "3D"
            // face; constrained devices remain on the 2D portrait instead.
            val assetPath = "avatar/mhr_mobile_lod3.glb"
            if (avatar3DRequestedAsset != assetPath) {
                avatar3DRequestedAsset = assetPath
                mhrAvatar3DView?.loadModel(assetPath)
            }
        } else {
            mhrAvatar3DView?.setRenderingEnabled(false)
        }
        applyAvatarPresentationMode(profile)
        runtimeWorkloads.updateProfile(profile)
        val appliedProfile = runtimeWorkloads.currentProfile()
        scheduleModelProfileUpdate(
            PendingModelProfile(appliedProfile, hardware.availableRamMb, hardware.logicalCpuCores)
        )
        hardwareSummary.text = getString(
            R.string.hardware_summary,
            Build.VERSION.SDK_INT, hardware.logicalCpuCores, hardware.availableRamMb,
            hardware.totalRamMb, profile.tier.toString(), profile.avatarMode.toString(),
            hardware.gpuComputeAvailable.toString(),
        )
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
            appendLine("Parallel task limit: ${appliedProfile.maxParallelTasks}")
            appendLine("Local model memory budget: ${appliedProfile.maxLocalModelMemoryMb} MB")
            appendLine("Heavy background tasks: ${appliedProfile.allowBackgroundHeavyTasks}")
            appendLine("Runtime workload policy: applied")
            appendLine("Embedded GGUF path: ${java.io.File(filesDir, "models/qwen3-0.6b-q8_0.gguf").takeIf { it.isFile }?.absolutePath ?: java.io.File(filesDir, "models/automindai.gguf").absolutePath}")
            appendLine("Embedded GGUF: ${if (java.io.File(filesDir, "models/qwen3-0.6b-q8_0.gguf").isFile || java.io.File(filesDir, "models/automindai.gguf").isFile) "available" else "model file missing"}")
        }
    }

    /** Keep only the newest hardware profile instead of queueing stale telemetry. */
    private fun scheduleModelProfileUpdate(update: PendingModelProfile) {
        pendingModelProfile.set(update)
        schedulePendingModelProfileUpdate()
    }

    private fun schedulePendingModelProfileUpdate() {
        if (!profileUpdateScheduled.compareAndSet(false, true)) return
        try {
            localModelExecutor.execute {
                try {
                    while (true) {
                        val latest = pendingModelProfile.getAndSet(null) ?: break
                        embeddedModelManager.updateDeviceProfile(
                            latest.profile, latest.availableRamMb, latest.logicalCpuCores
                        )
                    }
                } finally {
                    profileUpdateScheduled.set(false)
                    if (pendingModelProfile.get() != null) schedulePendingModelProfileUpdate()
                }
            }
        } catch (_: RejectedExecutionException) {
            profileUpdateScheduled.set(false)
            // Keep the newest profile; the next monitor event retries it.
        }
    }

    private fun scheduleModelUnload() {
        if (!modelUnloadScheduled.compareAndSet(false, true)) return
        try {
            modelLifecycleExecutor.execute {
                try {
                    // Recheck because background voice may have started after the
                    // Activity queued this memory-pressure cleanup.
                    if (!BackgroundVoiceConversationService.isRunning(this)) {
                        embeddedModelManager.unload()
                    }
                } finally {
                    modelUnloadScheduled.set(false)
                }
            }
        } catch (_: RejectedExecutionException) {
            modelUnloadScheduled.set(false)
        }
    }

    private fun enqueueQwenModelDownload() {
        runCatching { QwenModelDownload.enqueue(applicationContext) }
            .onFailure { error ->
                if (!QwenModelDownload.isInstalled(applicationContext)) {
                    getSharedPreferences(QwenModelDownload.PREFS, MODE_PRIVATE).edit(commit = true) {
                        putString(QwenModelDownload.KEY_STATE, QwenModelDownload.STATE_FAILED)
                        putString(QwenModelDownload.KEY_ERROR, error.message ?: getString(R.string.knowledge_library_activity_13))
                    }
                    if (::output.isInitialized) {
                        output.text = getString(R.string.main_activity_36, error.message ?: getString(R.string.knowledge_library_activity_13))
                    }
                }
            }
        refreshQwenDownloadStatus()
    }

    private fun maybePromptForQwenModelSetup() {
        val preferences = getPreferences(MODE_PRIVATE)
        if (preferences.getBoolean(KEY_QWEN_SETUP_PROMPT_SHOWN, false)) return
        preferences.edit { putBoolean(KEY_QWEN_SETUP_PROMPT_SHOWN, true) }
        AlertDialog.Builder(this)
            .setTitle(R.string.qwen_model_setup_title)
            .setMessage(R.string.qwen_model_setup_message)
            .setNegativeButton(R.string.qwen_model_setup_later, null)
            .setPositiveButton(R.string.qwen_model_setup_download) { _, _ -> enqueueQwenModelDownload() }
            .show()
    }

    private fun refreshQwenDownloadStatus(retryFailed: Boolean = false) {
        if (qwenStatusView == null || !qwenStatusRefreshScheduled.compareAndSet(false, true)) return
        try {
            modelLifecycleExecutor.execute {
                val status = runCatching {
                    // Reconcile DownloadManager state whenever settings/Activity become
                    // visible. This recovers completed transfers whose broadcast or
                    // JobScheduler installation was missed by Android.
                    QwenModelDownload.resumeCompletedTransfer(
                        applicationContext,
                        retryFailed = retryFailed
                    )
                    val completedTransferAvailable = QwenModelDownload.hasCompletedTransfer(applicationContext)
                    // The installer commits its READY marker only after the pinned
                    // size/SHA-256 check. Switch the manager to that verified GGUF
                    // immediately, without requiring an Activity/process restart.
                    val downloadedModel = java.io.File(filesDir, "models/qwen3-0.6b-q8_0.gguf")
                    val legacyModel = java.io.File(filesDir, "models/automindai.gguf")
                    val selectedModel = downloadedModel.takeIf {
                        QwenModelDownload.isInstalled(applicationContext)
                    } ?: legacyModel
                    embeddedModelManager.updateModelFile(selectedModel)
                    val snapshot = QwenModelDownload.snapshot(applicationContext)
                    val error = getSharedPreferences(QwenModelDownload.PREFS, MODE_PRIVATE)
                        .getString(QwenModelDownload.KEY_ERROR, "неизвестна") ?: "неизвестна"
                    Triple(snapshot, error, completedTransferAvailable)
                }.getOrNull()
                mainHandler.post {
                    qwenStatusRefreshScheduled.set(false)
                    val statusView = qwenStatusView
                    if (isFinishing || isDestroyed || statusView == null || status == null) return@post
                    val (snapshot, error, completedTransferAvailable) = status
                    val presentation = QwenDownloadPresentation.from(
                        snapshot,
                        error,
                        completedTransferAvailable
                    )
                    statusView.text = presentation.statusText
                    localModelStatusView?.text = "Локальная Qwen3 0.6B: ${presentation.statusText}"
                    qwenDownloadButton?.apply {
                        isEnabled = presentation.downloadEnabled
                        text = presentation.buttonText
                    }
                }
            }
        } catch (_: RejectedExecutionException) {
            qwenStatusRefreshScheduled.set(false)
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

    override fun onStart() {
        super.onStart()
        if (::runtimeMonitor.isInitialized) runtimeMonitor.start()
        backgroundVoiceButton?.text = if (BackgroundVoiceConversationService.isRunning(this)) {
            "Остановить фоновый голосовой режим"
        } else {
            "Запустить фоновый голосовой режим"
        }
        mhrAvatar3DView?.setLifecycleActive(true)
        mhrAvatar3DView?.setRenderingEnabled(activeAvatar3D)
        mainHandler.removeCallbacks(qwenStatusRefresh)
        mainHandler.post(qwenStatusRefresh)
    }

    private fun cancelForegroundPcmCaptureForLifecycle() {
        if (!speechCapture.isRecording()) return
        ProcessMicrophoneReleaseGate.beginRelease()
        speechCapture.cancel {
            mainHandler.post {
                ProcessMicrophoneReleaseGate.confirmRelease()
                speechCaptureActive.set(false)
                if (!isFinishing && !isDestroyed) {
                    fasterWhisperButton?.apply {
                        text = getString(R.string.main_activity_18)
                        isEnabled = true
                    }
                    if (::output.isInitialized) output.text = "Запись отменена: приложение перешло в фон."
                }
            }
        }
    }

    override fun onStop() {
        mainHandler.removeCallbacks(qwenStatusRefresh)
        if (voiceConversationEnabled || voiceConversationStartPending) stopVoiceConversation()
        else cancelForegroundPcmCaptureForLifecycle()
        mhrAvatar3DView?.setLifecycleActive(false)
        if (::runtimeMonitor.isInitialized) runtimeMonitor.stop()
        super.onStop()
    }

    // Keep the granular trim callback for API 26+ devices; no equivalent
    // replacement signal exists for releasing the on-device model on pressure.
    @Suppress("DEPRECATION")
    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        // A running background voice session shares the same native model owner.
        // Do not unload its runtime while the Activity is leaving the foreground.
        if (level >= TRIM_MEMORY_RUNNING_LOW &&
            !BackgroundVoiceConversationService.isRunning(this)) {
            scheduleModelUnload()
        }
        if (::runtimeMonitor.isInitialized) runtimeMonitor.refresh()
    }

    override fun onResume() {
        super.onResume()
        modelLifecycleExecutor.execute {
                // TrainingEngineActivity writes the verified pointer while this
                // Activity is stopped. Re-read it off the UI thread and update
                // the native runtime when the user returns to the chat.
                val installed = LocalLoraAdapterStore(File(filesDir, "local-adapters")).readActive()
                val applied = embeddedModelManager.updateAdapter(
                    installed?.file,
                    installed?.scale ?: 1.0f
                )
                if (!applied && installed != null) {
                    // updateAdapter owns rollback semantics: it restores the last
                    // known-good adapter, or falls back to the base model if needed.
                    // Do not clear the selection again here, because that would unload
                    // an adapter that the manager has just successfully restored.
                    android.util.Log.w(
                        "AutoMindAI",
                        "Native LoRA switch was rejected; the model manager completed rollback/fallback."
                    )
                }
            }
    }

    override fun onDestroy() {
        voiceConversationEnabled = false
        voiceConversationStartPending = false
        mainHandler.removeCallbacks(voiceConversationRestart)
        singleShotRecognizer?.let { recognizer ->
            runCatching { recognizer.cancel() }
            runCatching { recognizer.destroy() }
        }
        singleShotRecognizer = null
        voiceConversationRecognizer?.let { recognizer ->
            runCatching { recognizer.cancel() }
            runCatching { recognizer.destroy() }
        }
        voiceConversationRecognizer = null
        if (::runtimeMonitor.isInitialized) runtimeMonitor.close()
        mhrAvatar3DView?.releaseRenderer()
        federationSubscriptions.forEach { runCatching { it.close() } }
        federationSubscriptions.clear()
        if (::socket.isInitialized) socket.close()
        avatarRelay.disconnect()
        ttsReady = false
        voiceOutput.close()
        tts?.shutdown()
        tts = null
        runtimeWorkloads.close()
        pendingModelProfile.set(null)
        // Keep the application-owned manager alive for a background voice service,
        // but release resident weights when no service still needs the shared runtime.
        runCatching {
            modelLifecycleExecutor.execute {
                if (!BackgroundVoiceConversationService.isRunning(this)) {
                    embeddedModelManager.unload()
                }
            }
        }
        modelLifecycleExecutor.shutdown()
        localModelExecutor.shutdown()
        ttsExecutor.shutdownNow()
        speechCapture.close()
        speechNetworkExecutor.shutdownNow()
        super.onDestroy()
    }
}


package com.automindai.speech

import android.content.Context
import android.media.MediaPlayer
import android.os.Handler
import android.os.Looper
import java.io.File
import java.io.FileOutputStream
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicLong

/**
 * Optional remote Qwen3-TTS playback.
 *
 * Generated audio is held in an app-cache temporary file only because Android's
 * MediaPlayer requires a file descriptor. The file is deleted after playback,
 * replacement, failure, or close. Microphone recordings are not handled here.
 */
internal class Qwen3TtsPlayback(context: Context) : AutoCloseable {
    private val appContext = context.applicationContext
    private val main = Handler(Looper.getMainLooper())
    // A single running synthesis plus one pending slot is sufficient. New
    // requests discard stale queued work instead of building an unbounded
    // backlog when the gateway is slow.
    private val worker = ThreadPoolExecutor(
        1,
        1,
        0L,
        TimeUnit.MILLISECONDS,
        ArrayBlockingQueue(1),
        { task -> Thread(task, "AutoMindAI-Qwen3TTS").apply { isDaemon = true } },
        ThreadPoolExecutor.AbortPolicy()
    )
    private val generation = AtomicLong(0)
    private val lock = Any()
    private var player: MediaPlayer? = null
    private var audioFile: File? = null
    private var activeGateway: SpeechEngineGateway? = null
    private var amplitudeTicker: Runnable? = null
    private var amplitudeTickerRequestId: Long? = null
    @Volatile private var closed = false

    fun speak(
        text: String,
        baseUrl: String,
        token: String,
        onStarted: () -> Unit,
        onFinished: () -> Unit,
        onFailure: (String) -> Unit,
        onAmplitudeAvailability: (Boolean) -> Unit,
        onAmplitude: (Float) -> Unit
    ) {
        if (closed || text.isBlank()) return
        val requestId = generation.incrementAndGet()
        stopCurrent()
        worker.queue.clear()
        try {
            worker.execute {
                val result = runCatching {
                    val gateway = SpeechEngineGateway(baseUrl, token)
                    val shouldStart = synchronized(lock) {
                        if (closed || generation.get() != requestId) {
                            false
                        } else {
                            activeGateway = gateway
                            true
                        }
                    }
                    if (!shouldStart) {
                        gateway.close()
                        throw java.util.concurrent.CancellationException("Superseded TTS request")
                    }
                    try {
                        gateway.synthesize(text)
                    } finally {
                        synchronized(lock) {
                            if (activeGateway === gateway) activeGateway = null
                        }
                        gateway.close()
                    }
                }
                if (closed || generation.get() != requestId) return@execute
                result.fold(
                    { audio ->
                        // Only uncompressed PCM WAV has a sample clock we can inspect.
                        // MP3/OGG remain supported for playback but use the visual fallback.
                        val envelope = if (audio.contentType == "audio/wav") {
                            PcmWavEnvelope.fromWav(audio.bytes)
                        } else null
                        val suffix = when (audio.contentType) {
                            "audio/mpeg" -> ".mp3"
                            "audio/ogg" -> ".ogg"
                            else -> ".wav"
                        }
                        val file = File.createTempFile("automindai-tts-", suffix, appContext.cacheDir)
                        try {
                            FileOutputStream(file).use { stream ->
                                stream.write(audio.bytes)
                                stream.fd.sync()
                            }
                            audio.bytes.fill(0)
                            main.post {
                                if (closed || generation.get() != requestId) {
                                    file.delete()
                                } else {
                                    startPlayback(
                                        requestId, file, envelope, onStarted, onFinished,
                                        onFailure, onAmplitudeAvailability, onAmplitude
                                    )
                                }
                            }
                        } catch (error: Exception) {
                            file.delete()
                            main.post {
                                if (!closed && generation.get() == requestId) {
                                    onFailure(error.message ?: "Не удалось подготовить аудио Qwen3-TTS.")
                                }
                            }
                        }
                    },
                    { error ->
                        main.post {
                            if (!closed && generation.get() == requestId) {
                                onFailure(error.message ?: "Ошибка Qwen3-TTS.")
                            }
                        }
                    }
                )
            }
        } catch (error: java.util.concurrent.RejectedExecutionException) {
            if (!closed && generation.get() == requestId) {
                onFailure("Очередь Qwen3-TTS закрыта.")
            }
        }
    }

    /** Stop current playback and invalidate any in-flight synthesis result. */
    fun stop() {
        if (closed) return
        generation.incrementAndGet()
        worker.queue.clear()
        cancelActiveGateway()
        main.post {
            if (!closed) stopCurrent()
        }
    }

    private fun startPlayback(
        requestId: Long,
        file: File,
        envelope: PcmWavEnvelope?,
        onStarted: () -> Unit,
        onFinished: () -> Unit,
        onFailure: (String) -> Unit,
        onAmplitudeAvailability: (Boolean) -> Unit,
        onAmplitude: (Float) -> Unit
    ) {
        if (closed || generation.get() != requestId) {
            file.delete()
            return
        }
        val media = runCatching {
            MediaPlayer().apply {
                setDataSource(file.absolutePath)
                setOnPreparedListener {
                    if (closed || generation.get() != requestId) {
                        release()
                        file.delete()
                    } else {
                        synchronized(lock) {
                            player = this
                            audioFile = file
                        }
                        runCatching { start() }.onSuccess {
                            onAmplitudeAvailability(envelope != null)
                            onStarted()
                            if (envelope != null) {
                                startAmplitudeTicker(requestId, this, envelope, onAmplitude)
                            } else {
                                onAmplitude(0f)
                            }
                        }.onFailure {
                            onAmplitudeAvailability(false)
                            onAmplitude(0f)
                            finish(requestId, file, this)
                            onFailure(it.message ?: "Не удалось воспроизвести Qwen3-TTS.")
                        }
                    }
                }
                setOnCompletionListener {
                    if (finish(requestId, file, this)) onFinished()
                }
                setOnErrorListener { mp, what, extra ->
                    if (finish(requestId, file, mp)) {
                        onAmplitudeAvailability(false)
                        onAmplitude(0f)
                        onFailure("Ошибка воспроизведения Qwen3-TTS ($what/$extra).")
                    }
                    true
                }
                prepareAsync()
            }
        }.onFailure {
            file.delete()
            onAmplitudeAvailability(false)
            onAmplitude(0f)
            onFailure(it.message ?: "Не удалось открыть аудио Qwen3-TTS.")
        }
        if (media.isFailure) return
    }

    private fun startAmplitudeTicker(
        requestId: Long,
        media: MediaPlayer,
        envelope: PcmWavEnvelope,
        onAmplitude: (Float) -> Unit
    ) {
        stopAmplitudeTicker()
        val ticker = object : Runnable {
            override fun run() {
                val isCurrentPlayer = synchronized(lock) { player === media }
                if (closed || generation.get() != requestId || !isCurrentPlayer) {
                    if (amplitudeTicker === this) {
                        amplitudeTicker = null
                        amplitudeTickerRequestId = null
                    }
                    return
                }
                val position = runCatching { media.currentPosition.toLong() }.getOrDefault(-1L)
                if (position >= 0L) onAmplitude(envelope.amplitudeAt(position))
                val playing = runCatching { media.isPlaying }.getOrDefault(false)
                if (playing && !closed && generation.get() == requestId) {
                    main.postDelayed(this, 33L)
                } else if (amplitudeTicker === this) {
                    amplitudeTicker = null
                    amplitudeTickerRequestId = null
                    onAmplitude(0f)
                }
            }
        }
        amplitudeTicker = ticker
        amplitudeTickerRequestId = requestId
        main.post(ticker)
    }

    /** Stop only the owning request's ticker, unless the caller requests a full stop. */
    private fun stopAmplitudeTicker(requestId: Long? = null) {
        if (requestId != null && amplitudeTickerRequestId != requestId) return
        amplitudeTicker?.let(main::removeCallbacks)
        amplitudeTicker = null
        amplitudeTickerRequestId = null
    }

    private fun finish(requestId: Long, file: File, media: MediaPlayer): Boolean {
        // A late callback from an older MediaPlayer must not cancel the newer
        // playback request's ticker.
        stopAmplitudeTicker(requestId)
        val current = generation.get() == requestId
        synchronized(lock) {
            if (player === media) player = null
            if (audioFile == file) audioFile = null
        }
        runCatching { media.release() }
        file.delete()
        return current && !closed
    }

    private fun cancelActiveGateway() {
        val gateway = synchronized(lock) {
            activeGateway.also { activeGateway = null }
        }
        gateway?.cancelCurrentRequest()
    }

    private fun stopCurrent() {
        stopAmplitudeTicker()
        cancelActiveGateway()
        synchronized(lock) {
            player?.let { current ->
                runCatching { current.stop() }
                runCatching { current.reset() }
                runCatching { current.release() }
            }
            player = null
            audioFile?.delete()
            audioFile = null
        }
    }

    override fun close() {
        if (closed) return
        closed = true
        generation.incrementAndGet()
        worker.queue.clear()
        stopCurrent()
        worker.shutdownNow()
    }
}

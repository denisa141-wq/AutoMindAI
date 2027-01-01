package com.automindai.speech

import android.content.Context
import android.media.MediaPlayer
import android.os.Handler
import android.os.Looper
import java.io.File
import java.io.FileOutputStream
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicLong
import java.util.concurrent.atomic.AtomicReference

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
    private val worker = Executors.newSingleThreadExecutor { task ->
        Thread(task, "AutoMindAI-Qwen3TTS").apply { isDaemon = true }
    }
    private val generation = AtomicLong(0)
    private val activeGateway = AtomicReference<SpeechEngineGateway?>(null)
    private val lock = Any()
    private var player: MediaPlayer? = null
    private var audioFile: File? = null
    @Volatile private var closed = false

    fun speak(
        text: String,
        baseUrl: String,
        token: String,
        onStarted: () -> Unit,
        onFinished: () -> Unit,
        onFailure: (String) -> Unit
    ) {
        if (closed || text.isBlank()) return
        val requestId = generation.incrementAndGet()
        activeGateway.getAndSet(null)?.close()
        stopCurrent()
        try {
            worker.execute {
                if (closed || generation.get() != requestId) return@execute
                val gateway = runCatching { SpeechEngineGateway(baseUrl, token) }.getOrNull()
                val result = if (gateway == null) {
                    Result.failure<SpeechEngineGateway.SpeechResult>(IllegalStateException("Не удалось создать Speech Gateway"))
                } else if (closed || generation.get() != requestId) {
                    gateway.close()
                    return@execute
                } else {
                    activeGateway.set(gateway)
                    if (closed || generation.get() != requestId) {
                        activeGateway.compareAndSet(gateway, null)
                        gateway.close()
                        return@execute
                    }
                    runCatching { gateway.synthesize(text) }.also {
                        activeGateway.compareAndSet(gateway, null)
                        gateway.close()
                    }
                }
                if (closed || generation.get() != requestId) return@execute
                result.fold(
                    { audio ->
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
                                    startPlayback(requestId, file, onStarted, onFinished, onFailure)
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
            onFailure("Очередь Qwen3-TTS закрыта.")
        }
    }

    /** Stop current playback and invalidate any in-flight synthesis result. */
    fun stop() {
        if (closed) return
        generation.incrementAndGet()
        activeGateway.getAndSet(null)?.close()
        main.post {
            if (!closed) stopCurrent()
        }
    }

    private fun startPlayback(
        requestId: Long,
        file: File,
        onStarted: () -> Unit,
        onFinished: () -> Unit,
        onFailure: (String) -> Unit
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
                        runCatching { start() }.onSuccess { onStarted() }.onFailure {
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
                        onFailure("Ошибка воспроизведения Qwen3-TTS ($what/$extra).")
                    }
                    true
                }
                prepareAsync()
            }
        }.onFailure {
            file.delete()
            onFailure(it.message ?: "Не удалось открыть аудио Qwen3-TTS.")
        }
        if (media.isFailure) return
    }

    private fun finish(requestId: Long, file: File, media: MediaPlayer): Boolean {
        val current = generation.get() == requestId
        synchronized(lock) {
            if (player === media) player = null
            if (audioFile == file) audioFile = null
        }
        runCatching { media.release() }
        file.delete()
        return current && !closed
    }

    private fun stopCurrent() {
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
        activeGateway.getAndSet(null)?.close()
        stopCurrent()
        worker.shutdownNow()
    }
}

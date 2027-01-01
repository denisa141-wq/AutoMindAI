package com.automindai

import android.media.AudioFormat
import android.media.AudioRecord
import android.media.MediaRecorder
import android.os.SystemClock
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference

/**
 * Explicit, foreground-only microphone capture for the v1 Faster-Whisper ingress.
 *
 * Captures mono PCM16LE at 16 kHz, emits bounded independent chunks and never
 * writes microphone data to persistent storage. The caller owns permission
 * checks, authenticated transport and lifecycle cancellation.
 */
internal class AndroidPcmAudioRecorder {
    companion object {
        const val SAMPLE_RATE_HZ = 16_000
        const val CHANNELS = 1
        const val MAX_CHUNK_BYTES = 256 * 1024
        const val MAX_AUDIO_BYTES = 960_000

        internal fun isValidPcmChunkSize(size: Int): Boolean =
            size in 1..MAX_CHUNK_BYTES && size % 2 == 0

        internal fun isSpeechLevel(rms: Int, threshold: Int): Boolean =
            rms >= threshold && threshold in 1..32_767

        internal fun shouldEndAfterSilence(
            speechDetected: Boolean,
            nowMs: Long,
            lastSpeechAtMs: Long,
            timeoutMs: Long
        ): Boolean = speechDetected && timeoutMs > 0L &&
            nowMs >= lastSpeechAtMs && nowMs - lastSpeechAtMs >= timeoutMs

        private const val READ_BUFFER_BYTES = 8 * 1024
    }

    private val executor = Executors.newSingleThreadExecutor { runnable ->
        Thread(runnable, "AutoMindAI-PcmCapture").apply { isDaemon = true }
    }
    private val recording = AtomicBoolean(false)
    private val closed = AtomicBoolean(false)
    private val cancelled = AtomicBoolean(false)
    private val stopRequested = AtomicBoolean(false)
    private val activeRecorder = AtomicReference<AudioRecord?>(null)

    /**
     * Starts one bounded capture. All callbacks execute on the capture thread.
     * Return false if a capture is already active or the executor is closed.
     */
    fun start(
        onChunk: (ByteArray) -> Unit,
        onComplete: (Int) -> Unit,
        onCancelled: () -> Unit,
        onError: (String) -> Unit,
        silenceTimeoutMs: Long = 0L,
        speechThresholdRms: Int = 500
    ): Boolean {
        if (closed.get() || !recording.compareAndSet(false, true)) return false
        cancelled.set(false)
        stopRequested.set(false)
        return try {
            executor.execute {
                capture(onChunk, onComplete, onCancelled, onError, silenceTimeoutMs, speechThresholdRms)
            }
            true
        } catch (_: RejectedExecutionException) {
            recording.set(false)
            false
        }
    }

    /** Finishes the current bounded capture and returns the recorded PCM bytes to the caller. */
    fun stop() {
        stopRequested.set(true)
        activeRecorder.get()?.let { recorder -> runCatching { recorder.stop() } }
    }

    /** Cancels an active read and discards its partial recording. */
    fun cancel() {
        cancelled.set(true)
        activeRecorder.get()?.let { recorder ->
            runCatching { recorder.stop() }
        }
    }

    fun isRecording(): Boolean = recording.get()

    private fun capture(
        onChunk: (ByteArray) -> Unit,
        onComplete: (Int) -> Unit,
        onCancelled: () -> Unit,
        onError: (String) -> Unit,
        silenceTimeoutMs: Long,
        speechThresholdRms: Int
    ) {
        var recorder: AudioRecord? = null
        var totalBytes = 0
        var speechDetected = false
        var lastSpeechAt = 0L
        try {
            val minimum = AudioRecord.getMinBufferSize(
                SAMPLE_RATE_HZ,
                AudioFormat.CHANNEL_IN_MONO,
                AudioFormat.ENCODING_PCM_16BIT
            )
            check(minimum in 1..(MAX_CHUNK_BYTES / 2)) {
                "Android не поддерживает безопасный размер буфера PCM 16 кГц."
            }
            val bufferBytes = maxOf(minimum * 2, READ_BUFFER_BYTES)
            recorder = AudioRecord(
                MediaRecorder.AudioSource.VOICE_RECOGNITION,
                SAMPLE_RATE_HZ,
                AudioFormat.CHANNEL_IN_MONO,
                AudioFormat.ENCODING_PCM_16BIT,
                bufferBytes
            )
            check(recorder.state == AudioRecord.STATE_INITIALIZED) {
                "Не удалось инициализировать микрофон Android."
            }
            activeRecorder.set(recorder)
            if (cancelled.get()) {
                onCancelled()
                return
            }
            recorder.startRecording()
            check(recorder.recordingState == AudioRecord.RECORDSTATE_RECORDING) {
                "Android не запустил запись микрофона."
            }

            val buffer = ByteArray(READ_BUFFER_BYTES)
            while (!cancelled.get() && !stopRequested.get() && totalBytes < MAX_AUDIO_BYTES) {
                val requested = minOf(buffer.size, MAX_AUDIO_BYTES - totalBytes)
                val count = recorder.read(buffer, 0, requested, AudioRecord.READ_BLOCKING)
                if (cancelled.get() || stopRequested.get()) break
                if (count == AudioRecord.ERROR_DEAD_OBJECT) {
                    throw IllegalStateException("Аудиоустройство отключилось во время записи.")
                }
                if (count < 0) {
                    throw IllegalStateException("Ошибка чтения аудио Android: $count")
                }
                if (count == 0) continue
                check(isValidPcmChunkSize(count)) { "Android вернул некорректный PCM16LE фрагмент." }
                var squareSum = 0.0
                var samples = 0
                var index = 0
                while (index + 1 < count) {
                    val sample = ((buffer[index + 1].toInt() shl 8) or
                        (buffer[index].toInt() and 0xff)).toShort().toInt()
                    squareSum += sample.toDouble() * sample.toDouble()
                    samples++
                    index += 2
                }
                val rms = if (samples == 0) 0 else kotlin.math.sqrt(squareSum / samples).toInt()
                val now = SystemClock.elapsedRealtime()
                if (isSpeechLevel(rms, speechThresholdRms.coerceIn(1, 32_767))) {
                    speechDetected = true
                    lastSpeechAt = now
                }
                onChunk(buffer.copyOf(count))
                totalBytes += count
                if (shouldEndAfterSilence(speechDetected, now, lastSpeechAt, silenceTimeoutMs)) {
                    break
                }
            }

            if (cancelled.get()) {
                onCancelled()
            } else if (totalBytes > 0) {
                onComplete(totalBytes)
            } else {
                onError("Микрофон не передал аудиоданные.")
            }
        } catch (error: SecurityException) {
            if (cancelled.get()) onCancelled()
            else onError("Нет разрешения на использование микрофона Android.")
        } catch (error: Exception) {
            if (cancelled.get()) onCancelled()
            else onError(error.message ?: "Не удалось записать аудио.")
        } finally {
            activeRecorder.set(null)
            recorder?.let { runCatching { it.release() } }
            recording.set(false)
        }
    }

    fun close() {
        if (closed.compareAndSet(false, true)) {
            cancel()
            executor.shutdownNow()
        }
    }
}

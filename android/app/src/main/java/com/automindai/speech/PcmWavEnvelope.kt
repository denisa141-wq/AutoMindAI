package com.automindai.speech

import kotlin.math.ceil
import kotlin.math.sqrt

/**
 * Small, bounded RMS envelope extracted from decoded PCM WAV samples.
 *
 * This is an audio-energy mouth-motion signal, not phoneme or viseme alignment.
 * Unsupported containers/codecs deliberately return null so callers can use a
 * clearly-labelled approximate animation rather than pretending to know timing.
 */
internal class PcmWavEnvelope private constructor(
    private val values: FloatArray,
    private val windowMs: Int
) {
    val durationMs: Long
        get() = values.size.toLong() * windowMs

    fun amplitudeAt(positionMs: Long): Float {
        if (positionMs < 0L || positionMs >= durationMs || values.isEmpty()) return 0f
        return values[(positionMs / windowMs).toInt()].coerceIn(0f, 1f)
    }

    companion object {
        private const val DEFAULT_WINDOW_MS = 20
        private const val MIN_SAMPLE_RATE = 8_000
        private const val MAX_SAMPLE_RATE = 192_000
        private const val MAX_CHANNELS = 8
        private const val MAX_DURATION_MS = 120_000L
        private const val NOISE_FLOOR = 0.012f
        private const val AMPLITUDE_GAIN = 4.5f

        /**
         * Parses only standard RIFF/WAVE PCM (format 1) and IEEE float32 (format 3).
         * Returns null for malformed/unsupported WAVs and compressed audio.
         */
        @JvmStatic
        fun fromWav(bytes: ByteArray, windowMs: Int = DEFAULT_WINDOW_MS): PcmWavEnvelope? {
            if (bytes.size < 44 || windowMs !in 10..50) return null
            if (!asciiEquals(bytes, 0, "RIFF") || !asciiEquals(bytes, 8, "WAVE")) return null

            val declaredRiffSize = uint32(bytes, 4) ?: return null
            val riffEndLong = declaredRiffSize + 8L
            if (riffEndLong < 44L || riffEndLong > bytes.size.toLong()) return null
            val riffEnd = riffEndLong.toInt()

            var cursor = 12
            var format: Int? = null
            var channels: Int? = null
            var sampleRate: Int? = null
            var bitsPerSample: Int? = null
            var blockAlign: Int? = null
            var dataOffset = -1
            var dataLength = 0

            while (cursor <= riffEnd - 8) {
                val chunkSizeLong = uint32(bytes, cursor + 4) ?: return null
                val chunkStart = cursor + 8
                val chunkEndLong = chunkStart.toLong() + chunkSizeLong
                if (chunkEndLong > riffEnd.toLong() || chunkEndLong < chunkStart.toLong()) return null
                val chunkEnd = chunkEndLong.toInt()

                when {
                    asciiEquals(bytes, cursor, "fmt ") -> {
                        if (chunkSizeLong < 16L) return null
                        format = uint16(bytes, chunkStart)
                        channels = uint16(bytes, chunkStart + 2)
                        sampleRate = uint32(bytes, chunkStart + 4)?.takeIf { it <= Int.MAX_VALUE }?.toInt()
                        blockAlign = uint16(bytes, chunkStart + 12)
                        bitsPerSample = uint16(bytes, chunkStart + 14)
                    }
                    asciiEquals(bytes, cursor, "data") && dataOffset < 0 -> {
                        dataOffset = chunkStart
                        dataLength = chunkSizeLong.toInt()
                    }
                }

                val next = chunkEndLong + (chunkSizeLong and 1L)
                if (next > riffEnd.toLong() || next <= cursor.toLong()) break
                cursor = next.toInt()
            }

            val encoding = format ?: return null
            val channelCount = channels ?: return null
            val rate = sampleRate ?: return null
            val bits = bitsPerSample ?: return null
            val align = blockAlign ?: return null
            if (encoding != 1 && encoding != 3) return null
            if (channelCount !in 1..MAX_CHANNELS || rate !in MIN_SAMPLE_RATE..MAX_SAMPLE_RATE) return null
            if (encoding == 3 && bits != 32) return null
            if (encoding == 1 && bits !in setOf(8, 16, 24, 32)) return null

            val bytesPerSample = bits / 8
            if (align < channelCount * bytesPerSample || align <= 0 ||
                dataOffset < 0 || dataLength < align || dataLength % align != 0) return null

            val frameCount = dataLength / align
            val durationMs = frameCount.toLong() * 1_000L / rate
            if (frameCount <= 0 || durationMs !in 1L..MAX_DURATION_MS) return null

            val framesPerWindow = maxOf(1, (rate.toLong() * windowMs / 1_000L).toInt())
            val windowCount = ceil(frameCount.toDouble() / framesPerWindow).toInt()
            if (windowCount !in 1..(MAX_DURATION_MS / windowMs).toInt() + 1) return null
            val envelope = FloatArray(windowCount)

            var frame = 0
            var window = 0
            while (frame < frameCount) {
                val frameEnd = minOf(frameCount, frame + framesPerWindow)
                var squareSum = 0.0
                var sampleCount = 0
                while (frame < frameEnd) {
                    val base = dataOffset + frame * align
                    for (channel in 0 until channelCount) {
                        val sampleOffset = base + channel * bytesPerSample
                        val sample = readNormalizedSample(bytes, sampleOffset, bits, encoding) ?: return null
                        squareSum += sample.toDouble() * sample.toDouble()
                        sampleCount++
                    }
                    frame++
                }
                val rms = if (sampleCount == 0) 0f else sqrt(squareSum / sampleCount).toFloat()
                envelope[window++] = ((rms - NOISE_FLOOR).coerceAtLeast(0f) * AMPLITUDE_GAIN)
                    .coerceIn(0f, 1f)
            }
            return PcmWavEnvelope(envelope, windowMs)
        }

        private fun readNormalizedSample(bytes: ByteArray, offset: Int, bits: Int, encoding: Int): Float? {
            if (offset < 0 || offset + bits / 8 > bytes.size) return null
            if (encoding == 3) {
                val raw = int32(bytes, offset) ?: return null
                val sample = Float.fromBits(raw)
                return sample.takeIf { it.isFinite() }?.coerceIn(-1f, 1f)
            }
            return when (bits) {
                8 -> ((bytes[offset].toInt() and 0xff) - 128) / 128f
                16 -> (int16(bytes, offset) ?: return null) / 32768f
                24 -> {
                    var value = (bytes[offset].toInt() and 0xff) or
                        ((bytes[offset + 1].toInt() and 0xff) shl 8) or
                        ((bytes[offset + 2].toInt() and 0xff) shl 16)
                    if ((value and 0x800000) != 0) value = value or -0x1000000
                    value / 8_388_608f
                }
                32 -> ((int32(bytes, offset) ?: return null).toDouble() / 2_147_483_648.0).toFloat()
                else -> null
            }?.takeIf { it.isFinite() }
        }

        private fun asciiEquals(bytes: ByteArray, offset: Int, expected: String): Boolean {
            if (offset < 0 || offset + expected.length > bytes.size) return false
            for (index in expected.indices) {
                if (bytes[offset + index].toInt() != expected[index].code) return false
            }
            return true
        }

        private fun uint16(bytes: ByteArray, offset: Int): Int? {
            if (offset < 0 || offset + 2 > bytes.size) return null
            return (bytes[offset].toInt() and 0xff) or
                ((bytes[offset + 1].toInt() and 0xff) shl 8)
        }

        private fun int16(bytes: ByteArray, offset: Int): Int? {
            val value = uint16(bytes, offset) ?: return null
            return if ((value and 0x8000) != 0) value - 0x1_0000 else value
        }

        private fun uint32(bytes: ByteArray, offset: Int): Long? {
            val value = int32(bytes, offset) ?: return null
            return value.toLong() and 0xffff_ffffL
        }

        private fun int32(bytes: ByteArray, offset: Int): Int? {
            if (offset < 0 || offset + 4 > bytes.size) return null
            return (bytes[offset].toInt() and 0xff) or
                ((bytes[offset + 1].toInt() and 0xff) shl 8) or
                ((bytes[offset + 2].toInt() and 0xff) shl 16) or
                (bytes[offset + 3].toInt() shl 24)
        }
    }
}

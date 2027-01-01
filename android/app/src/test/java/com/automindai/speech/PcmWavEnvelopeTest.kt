package com.automindai.speech

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream

class PcmWavEnvelopeTest {
    @Test
    fun silenceProducesClosedMouthEnvelopeAndOutOfRangeSamplesAreZero() {
        val envelope = PcmWavEnvelope.fromWav(wav(ShortArray(1_600)))
        assertNotNull(envelope)
        assertEquals(0f, envelope!!.amplitudeAt(0), 0.0001f)
        assertEquals(0f, envelope.amplitudeAt(30), 0.0001f)
        assertEquals(0f, envelope.amplitudeAt(-1), 0.0001f)
        assertEquals(0f, envelope.amplitudeAt(envelope.durationMs), 0.0001f)
    }

    @Test
    fun audiblePcmProducesBoundedAmplitudeAtPlaybackPositions() {
        val envelope = PcmWavEnvelope.fromWav(wav(ShortArray(1_600) { 20_000 }))
        assertNotNull(envelope)
        assertTrue(envelope!!.amplitudeAt(0) > 0.5f)
        assertEquals(1f, envelope.amplitudeAt(20), 0.0001f)
        assertTrue(envelope.amplitudeAt(0) in 0f..1f)
    }

    @Test
    fun parserHandlesPaddedChunksAndInterleavedStereoChannels() {
        val stereo = ShortArray(3_200) { index -> if (index % 2 == 0) 0 else 8_000 }
        val envelope = PcmWavEnvelope.fromWav(wav(stereo, channels = 2, includeOddJunkChunk = true))
        assertNotNull(envelope)
        assertTrue(envelope!!.amplitudeAt(0) > 0.2f)
        assertTrue(envelope.amplitudeAt(0) < 1f)
    }

    @Test
    fun malformedAndCompressedContainersAreRejected() {
        assertNull(PcmWavEnvelope.fromWav(byteArrayOf(1, 2, 3, 4)))
        val valid = wav(ShortArray(160))
        valid[0] = 'X'.code.toByte()
        assertNull(PcmWavEnvelope.fromWav(valid))

        val truncated = wav(ShortArray(160)).copyOf().also {
            // Inflate the data-chunk length beyond the actual RIFF payload.
            val dataHeader = it.size - (160 * 2) - 8
            it[dataHeader + 4] = 0x7f
            it[dataHeader + 5] = 0x7f
            it[dataHeader + 6] = 0x7f
            it[dataHeader + 7] = 0x7f
        }
        assertNull(PcmWavEnvelope.fromWav(truncated))
    }

    @Test
    fun durationAndWindowCadenceAreBounded() {
        val envelope = PcmWavEnvelope.fromWav(wav(ShortArray(3_200)))
        assertNotNull(envelope)
        assertEquals(200L, envelope!!.durationMs)
        assertNull(PcmWavEnvelope.fromWav(wav(ShortArray(160)), windowMs = 5))
    }

    private fun wav(
        samples: ShortArray,
        sampleRate: Int = 16_000,
        channels: Int = 1,
        includeOddJunkChunk: Boolean = false
    ): ByteArray {
        require(samples.size % channels == 0)
        val data = ByteArrayOutputStream()
        samples.forEach { sample ->
            val value = sample.toInt()
            data.write(value and 0xff)
            data.write((value shr 8) and 0xff)
        }

        val format = ByteArrayOutputStream().apply {
            le16(1) // PCM
            le16(channels)
            le32(sampleRate)
            le32(sampleRate * channels * 2)
            le16(channels * 2)
            le16(16)
        }

        val chunks = ByteArrayOutputStream()
        if (includeOddJunkChunk) chunks.chunk("JUNK", byteArrayOf(7, 8, 9))
        chunks.chunk("fmt ", format.toByteArray())
        chunks.chunk("data", data.toByteArray())

        val output = ByteArrayOutputStream()
        output.write("RIFF".toByteArray(Charsets.US_ASCII))
        output.le32(0)
        output.write("WAVE".toByteArray(Charsets.US_ASCII))
        output.write(chunks.toByteArray())
        val bytes = output.toByteArray()
        val riffSize = bytes.size - 8
        for (index in 0..3) bytes[4 + index] = (riffSize ushr (8 * index)).toByte()
        return bytes
    }

    private fun ByteArrayOutputStream.chunk(id: String, payload: ByteArray) {
        write(id.toByteArray(Charsets.US_ASCII))
        le32(payload.size)
        write(payload)
        if (payload.size % 2 != 0) write(0)
    }

    private fun ByteArrayOutputStream.le16(value: Int) {
        write(value and 0xff)
        write((value ushr 8) and 0xff)
    }

    private fun ByteArrayOutputStream.le32(value: Int) {
        for (index in 0..3) write((value ushr (8 * index)) and 0xff)
    }
}

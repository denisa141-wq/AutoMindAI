package com.automindai

/**
 * Coordinates the independent microphone release signals used by Android
 * SpeechRecognizer and the direct AudioRecord fallback.
 * A timeout is a failed confirmation, not permission to hand the mic onward.
 */
internal class MicrophoneReleaseBarrier(
    expectsSpeechRecognizer: Boolean,
    expectsAudioRecord: Boolean
) {
    private var speechRecognizerReleased = !expectsSpeechRecognizer
    private var audioRecordReleased = !expectsAudioRecord
    private var releaseConfirmed = true

    @Synchronized
    fun markSpeechRecognizerReleased() {
        speechRecognizerReleased = true
    }

    @Synchronized
    fun markSpeechRecognizerReleaseUnconfirmed() {
        speechRecognizerReleased = true
        releaseConfirmed = false
    }

    @Synchronized
    fun markAudioRecordReleased() {
        audioRecordReleased = true
    }

    @Synchronized
    fun isSpeechRecognizerReleased(): Boolean = speechRecognizerReleased

    @Synchronized
    fun isReady(): Boolean = speechRecognizerReleased && audioRecordReleased

    @Synchronized
    fun isReleaseConfirmed(): Boolean = isReady() && releaseConfirmed
}

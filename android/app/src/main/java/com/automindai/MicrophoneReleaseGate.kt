package com.automindai

import java.util.concurrent.atomic.AtomicInteger

/**
 * Serializes microphone handoffs across Activity recreation within one process.
 * New capture stays blocked while a release is pending or has failed.
 */
internal class MicrophoneReleaseGate {
    private val state = AtomicInteger(AVAILABLE)

    fun beginRelease() {
        while (true) {
            val current = state.get()
            if (current == BLOCKED || current == RELEASING) return
            if (state.compareAndSet(AVAILABLE, RELEASING)) return
        }
    }

    fun confirmRelease() {
        state.compareAndSet(RELEASING, AVAILABLE)
    }

    fun block() {
        state.set(BLOCKED)
    }

    fun isBlocked(): Boolean = state.get() != AVAILABLE

    private companion object {
        const val AVAILABLE = 0
        const val RELEASING = 1
        const val BLOCKED = 2
    }
}

/** One gate shared by every microphone owner in this Android process. */
internal object ProcessMicrophoneReleaseGate {
    private val gate = MicrophoneReleaseGate()

    fun beginRelease() = gate.beginRelease()

    fun confirmRelease() = gate.confirmRelease()

    fun block() = gate.block()

    fun isBlocked(): Boolean = gate.isBlocked()
}

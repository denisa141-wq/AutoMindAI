package com.automindai.runtime

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.ScheduledExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Lifecycle-bound Android hardware monitor.
 *
 * Coalesces bursts of system events into a single pending collection. The
 * worker queue is bounded, collection runs off-main, and snapshots are
 * delivered on-main only while this monitor remains active.
 */
class AndroidRuntimeMonitor(
    context: Context,
    private val onSnapshot: (AndroidHardwareSnapshot) -> Unit
) : AutoCloseable {
    private val appContext = context.applicationContext
    private val powerManager =
        appContext.getSystemService(Context.POWER_SERVICE) as? PowerManager
    private val worker = ThreadPoolExecutor(
        1, 1, 0L, TimeUnit.MILLISECONDS, ArrayBlockingQueue(1)
    ) { runnable ->
        Thread(runnable, "automindai-hardware-monitor").apply { isDaemon = true }
    }
    private val mainHandler = Handler(Looper.getMainLooper())
    private val sensorPoller: ScheduledExecutorService = Executors.newSingleThreadScheduledExecutor { runnable ->
        Thread(runnable, "automindai-thermal-poller").apply { isDaemon = true }
    }
    @Volatile private var sensorPollTask: ScheduledFuture<*>? = null
    private val started = AtomicBoolean(false)
    private val closed = AtomicBoolean(false)
    private val refreshPending = AtomicBoolean(false)
    private val refreshScheduled = AtomicBoolean(false)
    private val lifecycleLock = Any()
    private var receiverRegistered = false
    private var thermalListenerRegistered = false

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(context: Context?, intent: Intent?) {
            when (intent?.action) {
                Intent.ACTION_BATTERY_CHANGED,
                Intent.ACTION_POWER_CONNECTED,
                Intent.ACTION_POWER_DISCONNECTED,
                PowerManager.ACTION_POWER_SAVE_MODE_CHANGED -> refresh()
            }
        }
    }

    private val thermalListener =
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q && powerManager != null) {
            PowerManager.OnThermalStatusChangedListener { refresh() }
        } else {
            null
        }

    fun start() {
        synchronized(lifecycleLock) {
            if (closed.get() || !started.compareAndSet(false, true)) return
            try {
                val filter = IntentFilter().apply {
                    addAction(Intent.ACTION_BATTERY_CHANGED)
                    addAction(Intent.ACTION_POWER_CONNECTED)
                    addAction(Intent.ACTION_POWER_DISCONNECTED)
                    addAction(PowerManager.ACTION_POWER_SAVE_MODE_CHANGED)
                }
                if (Build.VERSION.SDK_INT >= 33) {
                    appContext.registerReceiver(receiver, filter, Context.RECEIVER_NOT_EXPORTED)
                } else {
                    @Suppress("DEPRECATION")
                    appContext.registerReceiver(receiver, filter)
                }
                receiverRegistered = true

                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                    thermalListener?.let {
                        powerManager?.addThermalStatusListener({ command -> mainHandler.post(command) }, it)
                        thermalListenerRegistered = true
                    }
                }
                // Poll only while started; scheduling under the lifecycle lock
                // prevents stop() from racing with a late poll-task assignment.
                sensorPollTask = sensorPoller.scheduleWithFixedDelay(
                    { refresh() }, 10L, 10L, TimeUnit.SECONDS
                )
            } catch (failure: RuntimeException) {
                sensorPollTask?.cancel(false)
                sensorPollTask = null
                unregisterListenersLocked()
                started.set(false)
                return
            }
        }
        refresh()
    }

    fun refresh() {
        if (closed.get() || !started.get()) return
        refreshPending.set(true)
        scheduleRefresh()
    }

    private fun scheduleRefresh() {
        if (!started.get() || closed.get()) return
        if (!refreshScheduled.compareAndSet(false, true)) return
        try {
            worker.execute {
                try {
                    while (refreshPending.getAndSet(false) && started.get() && !closed.get()) {
                        val snapshot = runCatching {
                            AndroidHardwareCollector.collect(appContext)
                        }.getOrNull() ?: continue
                        mainHandler.post {
                            if (started.get() && !closed.get()) {
                                runCatching { onSnapshot(snapshot) }
                            }
                        }
                    }
                } finally {
                    refreshScheduled.set(false)
                    // Close the race where an event arrives as the worker exits.
                    if (refreshPending.get() && started.get() && !closed.get()) {
                        scheduleRefresh()
                    }
                }
            }
        } catch (_: RejectedExecutionException) {
            refreshScheduled.set(false)
        }
    }

    fun stop() {
        synchronized(lifecycleLock) {
            if (!started.compareAndSet(true, false)) return
            refreshPending.set(false)
            sensorPollTask?.cancel(false)
            sensorPollTask = null
            unregisterListenersLocked()
        }
    }

    private fun unregisterListenersLocked() {
        if (receiverRegistered) {
            runCatching { appContext.unregisterReceiver(receiver) }
            receiverRegistered = false
        }
        if (thermalListenerRegistered) {
            // Thermal status listeners are only available from Android 10 (API 29).
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                thermalListener?.let { listener ->
                    runCatching { powerManager?.removeThermalStatusListener(listener) }
                }
            }
            thermalListenerRegistered = false
        }
    }

    override fun close() {
        if (!closed.compareAndSet(false, true)) return
        stop()
        refreshPending.set(false)
        worker.shutdownNow()
        sensorPoller.shutdownNow()
    }
}

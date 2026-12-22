package com.automindai.runtime

import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference

/**
 * Applies the selected Android runtime profile to real application work.
 *
 * Interactive requests remain available in every profile. Heavy background
 * jobs are rejected unless the policy explicitly allows them. Pool parallelism
 * follows the profile and is always bounded to the policy's task limit.
 */
class AndroidRuntimeWorkloadController : AutoCloseable {
    private val closed = AtomicBoolean(false)
    private val profile = AtomicReference(
        AndroidRuntimeProfile(
            tier = AndroidPerformanceTier.MINIMAL,
            avatarMode = AndroidAvatarMode.TWO_DIMENSIONAL,
            inferenceMode = AndroidInferenceMode.CLOUD_PREFERRED,
            maxParallelTasks = 1,
            maxLocalModelMemoryMb = 0L,
            allowBackgroundHeavyTasks = false,
            reduceAnimationRate = true
        )
    )
    private val executor = ThreadPoolExecutor(
        1, 1, 30L, TimeUnit.SECONDS, LinkedBlockingQueue()
    ).apply { allowCoreThreadTimeOut(false) }

    fun updateProfile(next: AndroidRuntimeProfile) {
        if (closed.get()) return
        val safeParallelism = next.maxParallelTasks.coerceIn(1, 2)
        synchronized(executor) {
            if (closed.get()) return
            val oldCore = executor.corePoolSize
            if (safeParallelism > oldCore) {
                executor.maximumPoolSize = safeParallelism
                executor.corePoolSize = safeParallelism
            } else {
                executor.corePoolSize = safeParallelism
                executor.maximumPoolSize = safeParallelism
            }
            profile.set(next.copy(maxParallelTasks = safeParallelism))
        }
    }

    fun currentProfile(): AndroidRuntimeProfile = profile.get()

    fun submitInteractive(task: () -> Unit): Boolean = submit(task)

    fun submitBackground(task: () -> Unit): Boolean {
        if (!profile.get().allowBackgroundHeavyTasks) return false
        return submit(task)
    }

    private fun submit(task: () -> Unit): Boolean {
        if (closed.get()) return false
        return try {
            executor.execute {
                if (!closed.get()) task()
            }
            true
        } catch (_: RejectedExecutionException) {
            false
        }
    }

    override fun close() {
        if (closed.compareAndSet(false, true)) executor.shutdownNow()
    }
}

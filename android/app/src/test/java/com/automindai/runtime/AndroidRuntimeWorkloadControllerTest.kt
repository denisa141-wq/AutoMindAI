package com.automindai.runtime

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import org.junit.Test

class AndroidRuntimeWorkloadControllerTest {
    @Test
    fun startsConservativelyAndRejectsHeavyBackgroundWork() {
        AndroidRuntimeWorkloadController().use { controller ->
            assertEquals(1, controller.currentProfile().maxParallelTasks)
            assertFalse(controller.currentProfile().allowBackgroundHeavyTasks)
            assertFalse(controller.submitBackground {})
        }
    }

    @Test
    fun profileUpdateEnablesOnlyPolicyApprovedBackgroundWork() {
        AndroidRuntimeWorkloadController().use { controller ->
            val high = AndroidRuntimeProfile(
                tier = AndroidPerformanceTier.HIGH,
                avatarMode = AndroidAvatarMode.THREE_DIMENSIONAL,
                inferenceMode = AndroidInferenceMode.LOCAL_PREFERRED,
                maxParallelTasks = 2,
                maxLocalModelMemoryMb = 2048L,
                allowBackgroundHeavyTasks = true,
                reduceAnimationRate = false
            )
            controller.updateProfile(high)
            assertEquals(2, controller.currentProfile().maxParallelTasks)
            assertTrue(controller.currentProfile().allowBackgroundHeavyTasks)
            assertTrue(controller.submitBackground {})
        }
    }

    @Test
    fun interactiveWorkIsAllowedInConservativeProfile() {
        AndroidRuntimeWorkloadController().use { controller ->
            assertTrue(controller.submitInteractive {})
        }
    }


    @Test
    fun rejectsExcessWorkInsteadOfGrowingAnUnboundedQueue() {
        AndroidRuntimeWorkloadController().use { controller ->
            val started = CountDownLatch(1)
            val release = CountDownLatch(1)
            assertTrue(controller.submitInteractive {
                started.countDown()
                release.await(2, TimeUnit.SECONDS)
            })
            assertTrue(started.await(1, TimeUnit.SECONDS))
            repeat(16) {
                assertTrue(controller.submitInteractive {})
            }
            assertFalse(controller.submitInteractive {})
            release.countDown()
        }
    }

    @Test
    fun closedControllerRejectsNewWork() {
        val controller = AndroidRuntimeWorkloadController()
        controller.close()
        assertFalse(controller.submitInteractive {})
        assertFalse(controller.submitBackground {})
    }
}

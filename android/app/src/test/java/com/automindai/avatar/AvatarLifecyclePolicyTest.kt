package com.automindai.avatar

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class AvatarLifecyclePolicyTest {
    @Test
    fun stoppedActivityNeverSchedulesOrRunsFrames() {
        assertFalse(AvatarLifecyclePolicy.shouldRunFrameLoop(false, false, false))
        assertFalse(AvatarLifecyclePolicy.shouldRunFrameLoop(false, false, true))
        assertFalse(AvatarLifecyclePolicy.shouldRunFrameLoop(false, true, true))
    }

    @Test
    fun activeActivityContinuesAsynchronousUploadBeforeModelIsReady() {
        assertTrue(AvatarLifecyclePolicy.shouldRunFrameLoop(true, false, false))
    }

    @Test
    fun readyModelRendersOnlyWhenSelected() {
        assertFalse(AvatarLifecyclePolicy.shouldRunFrameLoop(true, true, false))
        assertTrue(AvatarLifecyclePolicy.shouldRunFrameLoop(true, true, true))
    }
}

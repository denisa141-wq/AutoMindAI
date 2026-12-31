package com.automindai

import com.automindai.ai.QwenModelInstallJobService
import org.junit.Assert.assertTrue
import org.junit.Test

class AndroidWorkManagerConfigurationTest {
    @Test
    fun workManagerJobIdsDoNotCollideWithQwenModelInstallJob() {
        assertTrue(AutoMindAIApplication.WORK_MANAGER_JOB_ID_MIN > QwenModelInstallJobService.JOB_ID)
        assertTrue(AutoMindAIApplication.WORK_MANAGER_JOB_ID_MAX >= AutoMindAIApplication.WORK_MANAGER_JOB_ID_MIN)
    }
}

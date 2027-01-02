package com.automindai.training

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class TrainingEngineEndpointPolicyTest {
    @Test fun acceptsHttpsRoot() {
        assertNull(TrainingEngineEndpointPolicy.validateBaseUrl("https://training.example.com"))
    }

    @Test fun acceptsLoopbackHttpForLocalGateway() {
        assertNull(TrainingEngineEndpointPolicy.validateBaseUrl("http://127.0.0.1:8765"))
        assertNull(TrainingEngineEndpointPolicy.validateBaseUrl("http://localhost:8765"))
    }

    @Test fun rejectsRemoteHttp() {
        check(TrainingEngineEndpointPolicy.validateBaseUrl("http://training.example.com") != null)
    }

    @Test fun rejectsCredentialsQueryAndPath() {
        listOf(
            "https://user:pass@training.example.com",
            "https://training.example.com?token=secret",
            "https://training.example.com/training"
        ).forEach { value -> check(TrainingEngineEndpointPolicy.validateBaseUrl(value) != null) }
    }

    @Test fun jobLookupRejectsMalformedIdsBeforeNetworkAccess() {
        val client = TrainingEngineClient("https://training.example.com", "unused")
        val error = runCatching { client.job("../registry/versions") }.exceptionOrNull()
        assertEquals("Invalid training job id", error?.message)
    }
    @Test fun trainingReadinessAllowsGpuOnlyQloraSft() {
        assertEquals(true, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "sft", cpuTrainingEnabled = false,
            dpoCpuTrainingEnabled = false, qloraEnabled = true, useQlora = true,
        ))
        assertEquals(false, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "sft", cpuTrainingEnabled = false,
            dpoCpuTrainingEnabled = false, qloraEnabled = true, useQlora = false,
        ))
        assertEquals(false, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "sft", cpuTrainingEnabled = true,
            dpoCpuTrainingEnabled = false, qloraEnabled = false, useQlora = true,
        ))
        assertEquals(true, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "sft", cpuTrainingEnabled = true,
            dpoCpuTrainingEnabled = false, qloraEnabled = false, useQlora = false,
        ))
    }

    @Test fun trainingReadinessKeepsDpoOnItsOwnRuntimeProbe() {
        assertEquals(false, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "dpo", cpuTrainingEnabled = false,
            dpoCpuTrainingEnabled = false, qloraEnabled = true, useQlora = false,
        ))
        assertEquals(false, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "dpo", cpuTrainingEnabled = false,
            dpoCpuTrainingEnabled = true, qloraEnabled = true, useQlora = true,
        ))
        assertEquals(true, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "dpo", cpuTrainingEnabled = false,
            dpoCpuTrainingEnabled = true, qloraEnabled = false, useQlora = false,
        ))
        assertEquals(false, TrainingEngineEndpointPolicy.canStartTraining(
            mode = "other", cpuTrainingEnabled = true,
            dpoCpuTrainingEnabled = true, qloraEnabled = true, useQlora = false,
        ))
    }

}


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

    @Test fun parsesOnlyWellFormedSyntheticDatasetMetadata() {
        val payload = org.json.JSONObject().put(
            "datasets",
            org.json.JSONArray().put(
                org.json.JSONObject()
                    .put("name", "sft-train.jsonl")
                    .put("type", "sft")
                    .put("path", "/srv/training/datasets/sft-train.jsonl")
                    .put("record_count", 12)
                    .put("size_bytes", 4096)
                    .put("sha256", "a".repeat(64))
            )
        )
        val dataset = TrainingEngineClient.parseDatasets(payload).single()
        assertEquals("sft-train.jsonl", dataset.name)
        assertEquals("sft", dataset.type)
        assertEquals(12, dataset.recordCount)
        assertEquals(4096L, dataset.sizeBytes)
    }

    @Test fun rejectsDatasetPathOutsideServerListedFileShape() {
        val payload = org.json.JSONObject().put(
            "datasets",
            org.json.JSONArray().put(
                org.json.JSONObject()
                    .put("name", "sft-train.jsonl")
                    .put("type", "sft")
                    .put("path", "/srv/training/datasets/../datasets/sft-train.jsonl")
                    .put("record_count", 12)
                    .put("size_bytes", 4096)
                    .put("sha256", "a".repeat(64))
            )
        )
        check(runCatching { TrainingEngineClient.parseDatasets(payload) }.isFailure)
    }

    @Test fun rejectsUnsupportedDatasetTypesAndInvalidDigests() {
        val unsafeType = org.json.JSONObject().put(
            "datasets",
            org.json.JSONArray().put(
                org.json.JSONObject()
                    .put("name", "sft-train.jsonl")
                    .put("type", "raw")
                    .put("path", "/srv/training/datasets/sft-train.jsonl")
                    .put("record_count", 12)
                    .put("size_bytes", 4096)
                    .put("sha256", "a".repeat(64))
            )
        )
        val unsafeDigest = org.json.JSONObject().put(
            "datasets",
            org.json.JSONArray().put(
                org.json.JSONObject()
                    .put("name", "sft-train.jsonl")
                    .put("type", "sft")
                    .put("path", "/srv/training/datasets/sft-train.jsonl")
                    .put("record_count", 12)
                    .put("size_bytes", 4096)
                    .put("sha256", "bad")
            )
        )
        check(runCatching { TrainingEngineClient.parseDatasets(unsafeType) }.isFailure)
        check(runCatching { TrainingEngineClient.parseDatasets(unsafeDigest) }.isFailure)
    }

}


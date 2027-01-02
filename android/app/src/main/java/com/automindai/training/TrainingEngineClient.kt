package com.automindai.training

import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.net.HttpURLConnection
import java.net.URL

/**
 * Authenticated Android client for the optional server-side Training Engine.
 * Model files never pass through Android: the gateway trains against a validated
 * dataset and local model directory already present on the training host.
 */
class TrainingEngineClient(
    private val baseUrl: String,
    private val apiKey: String,
    private val connectTimeoutMs: Int = 8_000,
    private val readTimeoutMs: Int = 12_000
) {
    fun health(): JSONObject = get("/health")
    fun versions(): JSONObject = get("/registry/versions")
    fun datasets(): JSONArray = get("/datasets").optJSONArray("datasets") ?: JSONArray()

    fun job(jobId: String): JSONObject {
        require(jobId.matches(Regex("[a-f0-9]{16}"))) { "Invalid training job id" }
        return get("/jobs/$jobId")
    }

    fun submitTraining(
        mode: String,
        datasetPath: String,
        baseModel: String,
        useQlora: Boolean,
        epochs: Int,
        learningRate: Double,
        beta: Double,
        loraRank: Int
    ): JSONObject {
        require(mode == "sft" || mode == "dpo") { "Invalid training mode" }
        require(datasetPath.isNotBlank() && datasetPath.length <= 4096) { "Select a validated dataset" }
        require(baseModel.isNotBlank() && baseModel.length <= 4096) { "Enter an allowed local model path or model ID" }
        require(epochs in 1..10) { "Epochs must be between 1 and 10" }
        require(learningRate.isFinite() && learningRate > 0.0 && learningRate <= 0.01) { "Learning rate is out of range" }
        require(beta.isFinite() && beta > 0.0 && beta <= 2.0) { "DPO beta is out of range" }
        require(loraRank in 1..256) { "LoRA rank must be between 1 and 256" }

        val payload = JSONObject()
            .put("mode", mode)
            .put("dataset_path", datasetPath)
            .put("base_model", baseModel)
            .put("use_qlora", useQlora)
            .put("epochs", epochs)
            .put("lr", learningRate)
            .put("beta", beta)
            .put("lora_r", loraRank)
        return post("/train", payload)
    }

    fun approvalRequest(version: String, action: String): JSONObject {
        validateApprovalTarget(version, action)
        return get("/registry/$version/approval-request?action=$action")
    }

    fun activate(version: String, signature: String): JSONObject {
        validateApprovalTarget(version, "activate")
        return post("/registry/activate", approvalBody(version, signature))
    }

    fun rollback(version: String, signature: String): JSONObject {
        validateApprovalTarget(version, "rollback")
        return post("/registry/rollback", approvalBody(version, signature))
    }

    fun deactivate(signature: String): JSONObject =
        post("/registry/deactivate", approvalBody("base", signature))

    private fun approvalBody(version: String, signature: String): JSONObject {
        require(signature.isNotBlank() && signature.length <= 256) { "Paste the offline owner signature" }
        return JSONObject().put("version", version).put("signature", signature.trim())
    }

    private fun validateApprovalTarget(version: String, action: String) {
        require(action in setOf("activate", "rollback", "deactivate")) { "Invalid approval action" }
        if (action == "deactivate") {
            require(version == "base") { "Deactivation must target base" }
        } else {
            require(version.matches(Regex("v\\d{8}_\\d{6}_[a-f0-9]{8}"))) { "Invalid checkpoint version" }
        }
    }

    private fun get(path: String): JSONObject = request("GET", path, null)
    private fun post(path: String, payload: JSONObject): JSONObject = request("POST", path, payload)

    private fun request(method: String, path: String, payload: JSONObject?): JSONObject {
        require(TrainingEngineEndpointPolicy.validateBaseUrl(baseUrl) == null) {
            TrainingEngineEndpointPolicy.validateBaseUrl(baseUrl) ?: "Invalid Training Engine URL"
        }
        require(path.startsWith("/") && !path.contains("..")) { "Invalid Training Engine route" }
        val body = payload?.toString()?.toByteArray(Charsets.UTF_8)
        require(body == null || body.size <= MAX_REQUEST_BYTES) { "Training request is too large" }
        val connection = (URL(baseUrl.trimEnd('/') + path).openConnection() as HttpURLConnection).apply {
            requestMethod = method
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            instanceFollowRedirects = false
            useCaches = false
            setRequestProperty("Accept", "application/json")
            if (apiKey.isNotBlank()) setRequestProperty("X-API-Key", apiKey)
            if (body != null) {
                doOutput = true
                setRequestProperty("Content-Type", "application/json; charset=utf-8")
                setFixedLengthStreamingMode(body.size)
            }
        }
        try {
            if (body != null) connection.outputStream.use { it.write(body) }
            val status = connection.responseCode
            val stream = if (status in 200..299) connection.inputStream else connection.errorStream
            val bytes = stream?.use { readBounded(it, MAX_RESPONSE_BYTES) } ?: ByteArray(0)
            val text = bytes.toString(Charsets.UTF_8)
            if (status !in 200..299) {
                val detail = runCatching { JSONObject(text).optString("detail") }.getOrNull()
                val safeDetail = detail?.takeIf { it.isNotBlank() }?.take(240)
                throw IllegalStateException(safeDetail ?: "Training Engine HTTP $status")
            }
            return JSONObject(text)
        } finally {
            connection.disconnect()
        }
    }

    private fun readBounded(stream: java.io.InputStream, maxBytes: Int): ByteArray {
        val output = ByteArrayOutputStream()
        val buffer = ByteArray(DEFAULT_BUFFER_SIZE)
        while (true) {
            val read = stream.read(buffer)
            if (read < 0) break
            if (output.size() + read > maxBytes) throw IllegalStateException("Training Engine response is too large")
            output.write(buffer, 0, read)
        }
        return output.toByteArray()
    }

    companion object {
        private const val MAX_REQUEST_BYTES = 64 * 1024
        private const val MAX_RESPONSE_BYTES = 1024 * 1024
    }
}

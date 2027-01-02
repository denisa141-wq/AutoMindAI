package com.automindai.training

import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.net.HttpURLConnection
import java.net.URL

data class TrainingDataset(
    val name: String,
    val type: String,
    val path: String,
    val recordCount: Int,
    val sizeBytes: Long,
    val sha256: String
) {
    val displayLabel: String
        get() = "${type.uppercase()} · $name · $recordCount записей"
}

/**
 * Authenticated client for the optional SFT/DPO gateway.
 * Dataset discovery is read-only; training submissions use only server-listed
 * synthetic datasets with verified manifests. No Android conversation history
 * or model weights are uploaded by this client.
 */
class TrainingEngineClient(
    private val baseUrl: String,
    private val apiKey: String,
    private val connectTimeoutMs: Int = 8_000,
    private val readTimeoutMs: Int = 12_000
) {
    fun health(): JSONObject = get("/health")
    fun versions(): JSONObject = get("/registry/versions")
    fun datasets(): List<TrainingDataset> = parseDatasets(get("/datasets"))

    fun startTraining(dataset: TrainingDataset): String {
        validateDataset(dataset)
        val payload = JSONObject()
            .put("mode", dataset.type)
            .put("dataset_path", dataset.path)
            .put("base_model", DEFAULT_BASE_MODEL)
            .put("use_qlora", false)
            .put("epochs", 1)
            .put("lr", 2e-4)
            .put("lora_r", 16)
        val response = request("POST", "/train", payload)
        val jobId = response.optString("job_id", "")
        require(jobId.matches(Regex("[a-f0-9]{16}"))) {
            "Training Engine returned an invalid job id"
        }
        return jobId
    }

    fun job(jobId: String): JSONObject {
        require(jobId.matches(Regex("[a-f0-9]{16}"))) { "Invalid training job id" }
        return get("/jobs/$jobId")
    }

    private fun get(path: String): JSONObject = request("GET", path, null)

    private fun request(method: String, path: String, body: JSONObject?): JSONObject {
        require(TrainingEngineEndpointPolicy.validateBaseUrl(baseUrl) == null) {
            TrainingEngineEndpointPolicy.validateBaseUrl(baseUrl) ?: "Invalid Training Engine URL"
        }
        require(path.startsWith("/") && !path.contains("..") && !path.contains('?') && !path.contains('#'))
        val connection = (URL(baseUrl.trimEnd('/') + path).openConnection() as HttpURLConnection).apply {
            requestMethod = method
            connectTimeout = connectTimeoutMs
            readTimeout = readTimeoutMs
            instanceFollowRedirects = false
            setRequestProperty("Accept", "application/json")
            if (apiKey.isNotBlank()) setRequestProperty("X-API-Key", apiKey)
            if (body != null) {
                doOutput = true
                setRequestProperty("Content-Type", "application/json; charset=utf-8")
            }
        }
        try {
            if (body != null) {
                connection.outputStream.use { output ->
                    output.write(body.toString().toByteArray(Charsets.UTF_8))
                }
            }
            val status = connection.responseCode
            val stream = if (status in 200..299) connection.inputStream else connection.errorStream
            val responseBody = stream?.bufferedReader(Charsets.UTF_8)?.use { reader ->
                val result = StringBuilder()
                val buffer = CharArray(8 * 1024)
                while (true) {
                    val count = reader.read(buffer)
                    if (count < 0) break
                    if (result.length + count > MAX_RESPONSE_CHARS) {
                        throw IllegalStateException("Training Engine response exceeds the size limit")
                    }
                    result.append(buffer, 0, count)
                }
                result.toString()
            }.orEmpty()
            if (status !in 200..299) {
                val detail = runCatching { JSONObject(responseBody).optString("detail", "") }
                    .getOrDefault("")
                    .take(240)
                throw IllegalStateException(
                    if (detail.isBlank()) "Training Engine HTTP $status"
                    else "Training Engine HTTP $status: $detail"
                )
            }
            if (responseBody.isBlank()) throw IllegalStateException("Training Engine returned an empty response")
            return JSONObject(responseBody)
        } finally {
            connection.disconnect()
        }
    }

    companion object {
        private const val DEFAULT_BASE_MODEL = "Qwen/Qwen3-0.6B"
        private const val MAX_RESPONSE_CHARS = 1_048_576
        private const val MAX_DATASET_BYTES = 256L * 1024L * 1024L

        internal fun parseDatasets(payload: JSONObject): List<TrainingDataset> {
            val array: JSONArray = payload.optJSONArray("datasets")
                ?: throw IllegalStateException("Training Engine dataset list is missing")
            val result = ArrayList<TrainingDataset>(array.length())
            for (index in 0 until array.length()) {
                val item = array.optJSONObject(index)
                    ?: throw IllegalStateException("Training Engine dataset entry is invalid")
                val dataset = TrainingDataset(
                    name = item.optString("name", ""),
                    type = item.optString("type", ""),
                    path = item.optString("path", ""),
                    recordCount = item.optInt("record_count", 0),
                    sizeBytes = item.optLong("size_bytes", 0L),
                    sha256 = item.optString("sha256", "")
                )
                validateDataset(dataset)
                result += dataset
            }
            return result
        }

        private fun validateDataset(dataset: TrainingDataset) {
            require(dataset.name.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]{0,127}\\.jsonl"))) {
                "Training Engine returned an unsafe dataset name"
            }
            require(dataset.type == "sft" || dataset.type == "dpo") {
                "Training Engine returned an unsupported dataset type"
            }
            val path = File(dataset.path)
            require(
                path.isAbsolute &&
                    path.name == dataset.name &&
                    dataset.path.split('/').none { it == "." || it == ".." } &&
                    !dataset.path.contains('\u0000')
            ) {
                "Training Engine returned an unsafe dataset path"
            }
            require(dataset.recordCount > 0) { "Training Engine dataset is empty" }
            require(dataset.sizeBytes in 1..MAX_DATASET_BYTES) {
                "Training Engine dataset size is outside the allowed limit"
            }
            require(dataset.sha256.matches(Regex("[a-f0-9]{64}"))) {
                "Training Engine dataset SHA-256 is invalid"
            }
        }
    }
}

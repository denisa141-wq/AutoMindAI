package com.automindai.knowledge

import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import org.json.JSONObject
import java.io.Closeable
import java.net.URI
import java.util.concurrent.TimeUnit

/**
 * Optional authenticated semantic-memory transport.
 *
 * SQLite KnowledgeNoteStore remains the offline source of truth. This gateway
 * sends note/query text to the gateway, which owns one pinned embedding model
 * for both indexing and retrieval.
 */
internal class RemoteSemanticMemoryGateway(
    private val baseUrl: String,
    private val token: String,
    private val client: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(5, TimeUnit.SECONDS)
        .readTimeout(120, TimeUnit.SECONDS)
        .callTimeout(150, TimeUnit.SECONDS)
        .build()
) : Closeable {
    private val jsonType = "application/json; charset=utf-8".toMediaType()
    private val normalizedBaseUrl = normalizeBaseUrl(baseUrl)

    init {
        require(validateBaseUrl(normalizedBaseUrl) == null) { "Invalid memory gateway URL" }
        require(token.isNotBlank()) { "Memory gateway token is required" }
    }

    fun upsert(
        id: String,
        deviceId: String,
        title: String,
        body: String,
        updatedAt: Long
    ): Boolean {
        require(isUuid(id)) { "Note id must be a UUID" }
        require(deviceId.matches(Regex("[A-Za-z0-9._:-]{8,128}"))) { "Invalid device id" }
        require(title.isNotBlank() && title.length <= 120) { "Invalid note title" }
        require(body.isNotBlank() && body.length <= 20_000) { "Invalid note body" }
        require(updatedAt > 0) { "Invalid update timestamp" }
        val payload = JSONObject()
            .put("id", id)
            .put("device_id", deviceId)
            .put("title", title.trim())
            .put("body", body.trim())
            .put("updated_at", updatedAt)
        val request = request("$normalizedBaseUrl/v1/memory/notes")
            .post(payload.toString().toRequestBody(jsonType))
            .build()
        execute(request).use { response ->
            check(response.isSuccessful) { "Memory gateway HTTP ${response.code}" }
            return JSONObject(response.body?.string().orEmpty()).optBoolean("stored")
        }
    }

    fun delete(id: String, deviceId: String, deletedAt: Long): Boolean {
        require(isUuid(id)) { "Note id must be a UUID" }
        require(deviceId.matches(Regex("[A-Za-z0-9._:-]{8,128}"))) { "Invalid device id" }
        require(deletedAt > 0) { "Invalid deletion timestamp" }
        val payload = JSONObject()
            .put("device_id", deviceId)
            .put("deleted_at", deletedAt)
        val request = request("$normalizedBaseUrl/v1/memory/notes/$id")
            .delete(payload.toString().toRequestBody(jsonType))
            .build()
        execute(request).use { response ->
            check(response.isSuccessful) { "Memory gateway HTTP ${response.code}" }
            return JSONObject(response.body?.string().orEmpty()).optBoolean("deleted")
        }
    }

    fun search(query: String, limit: Int = 5): List<RemoteHit> {
        require(query.isNotBlank() && query.length <= 4_000) { "Invalid memory search query" }
        require(limit in 1..20) { "Search limit must be between 1 and 20" }
        val payload = JSONObject()
            .put("query", query.trim())
            .put("limit", limit)
        val request = request("$normalizedBaseUrl/v1/memory/search")
            .post(payload.toString().toRequestBody(jsonType))
            .build()
        execute(request).use { response ->
            check(response.isSuccessful) { "Memory gateway HTTP ${response.code}" }
            val rows = JSONObject(response.body?.string().orEmpty()).optJSONArray("results")
                ?: return emptyList()
            return buildList {
                for (i in 0 until rows.length()) {
                    val row = rows.optJSONObject(i) ?: continue
                    add(RemoteHit(
                        id = row.optString("id"),
                        title = row.optString("title"),
                        body = row.optString("body"),
                        score = row.optDouble("score", 0.0),
                        updatedAt = row.optLong("updated_at", 0L)
                    ))
                }
            }
        }
    }

    private fun request(url: String) = Request.Builder()
        .url(url)
        .header("Authorization", "Bearer $token")
        .header("Accept", "application/json")

    private fun execute(request: Request) = client.newCall(request).execute()

    override fun close() {
        client.dispatcher.cancelAll()
        client.connectionPool.evictAll()
    }

    data class RemoteHit(
        val id: String,
        val title: String,
        val body: String,
        val score: Double,
        val updatedAt: Long
    )

    companion object {
        fun normalizeBaseUrl(value: String): String = value.trim().trimEnd('/')

        fun validateBaseUrl(value: String): String? {
            val uri = runCatching { URI(normalizeBaseUrl(value)) }.getOrNull()
                ?: return "Invalid URL"
            return if (!uri.scheme.equals("https", true) || uri.host.isNullOrBlank() ||
                uri.rawUserInfo != null || uri.rawQuery != null || uri.rawFragment != null)
                "Memory gateway requires a clean HTTPS URL" else null
        }

        private fun isUuid(value: String): Boolean =
            runCatching { java.util.UUID.fromString(value).toString() == value.lowercase() }.getOrDefault(false)
    }
}

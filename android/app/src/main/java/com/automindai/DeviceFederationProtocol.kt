package com.automindai

import org.json.JSONArray
import org.json.JSONObject
import java.util.UUID

internal enum class GatewayRouteRole { ORCHESTRATOR, DIRECT_PEER, RELAY }

internal data class GatewayRoute(
    val endpoint: String,
    val role: GatewayRouteRole,
    val deviceId: String,
    val trusted: Boolean,
    val healthy: Boolean,
    val capabilities: Set<String>
)

internal data class DeviceEnvelope(
    val messageId: String,
    val idempotencyKey: String,
    val sourceDeviceId: String,
    val targetDeviceId: String,
    val kind: String,
    val type: String,
    val createdAtUnix: Long,
    val expiresAtUnix: Long,
    val sequence: Long,
    val capability: String,
    val payload: JSONObject,
    val hopCount: Int = 0,
    val visitedDevices: List<String> = listOf(sourceDeviceId),
    val payloadEncryption: String = TRANSPORT_TLS_ENCRYPTION
) {
    fun toJson(): JSONObject = JSONObject()
        .put("protocol", PROTOCOL_VERSION)
        .put("message_id", messageId)
        .put("idempotency_key", idempotencyKey)
        .put("source_device_id", sourceDeviceId)
        .put("target_device_id", targetDeviceId)
        .put("kind", kind)
        .put("type", type)
        .put("created_at", createdAtUnix)
        .put("expires_at", expiresAtUnix)
        .put("sequence", sequence)
        .put("capability", capability)
        .put("payload_encryption", payloadEncryption)
        .put("payload", payload)
        .put("hop_count", hopCount)
        .put("visited_devices", JSONArray(visitedDevices))

    companion object {
        const val PROTOCOL_VERSION = 1
        const val MAX_PAYLOAD_BYTES = 48 * 1024
        const val MAX_TTL_SECONDS = 24 * 60 * 60L
        const val MAX_HOPS = 4
        const val TRANSPORT_TLS_ENCRYPTION = "transport-tls-v1"

        private val capabilityByType = mapOf(
            "chat.message" to ("chat.exchange" to "event"),
            "device.heartbeat" to ("device.presence" to "event"),
            "device.capabilities" to ("device.presence" to "event"),
            "service.health" to ("device.presence" to "event"),
            "memory.note.upsert" to ("memory.write" to "event"),
            "memory.note.tombstone" to ("memory.write" to "event"),
            "memory.query" to ("memory.read" to "request"),
            "avatar.state" to ("avatar.present" to "event"),
            "speech.started" to ("avatar.present" to "event"),
            "speech.ended" to ("avatar.present" to "event"),
            "model.infer.request" to ("model.infer" to "request"),
            "model.infer.response" to ("model.infer" to "response"),
            "message.ack" to ("device.presence" to "ack"),
            "agent.status" to ("agent.collaboration" to "event"),
            "agent.capabilities" to ("agent.collaboration" to "event"),
            "agent.knowledge.proposal" to ("agent.collaboration" to "event"),
            "agent.validation.result" to ("agent.collaboration" to "event"),
            "trading.market.snapshot" to ("trading.paper" to "event"),
            "trading.signal" to ("trading.paper" to "event"),
            "trading.risk.decision" to ("trading.paper" to "event"),
            "trading.paper.fill" to ("trading.paper" to "event")
        )

        fun fromJson(json: JSONObject): DeviceEnvelope? = runCatching {
            val visitedJson = json.getJSONArray("visited_devices")
            val visited = buildList {
                for (index in 0 until visitedJson.length()) add(visitedJson.getString(index))
            }
            DeviceEnvelope(
                messageId = json.getString("message_id"),
                idempotencyKey = json.getString("idempotency_key"),
                sourceDeviceId = json.getString("source_device_id"),
                targetDeviceId = json.getString("target_device_id"),
                kind = json.getString("kind"),
                type = json.getString("type"),
                createdAtUnix = json.getLong("created_at"),
                expiresAtUnix = json.getLong("expires_at"),
                sequence = when (val rawSequence = json.get("sequence")) {
                    is Int -> rawSequence.toLong()
                    is Long -> rawSequence
                    else -> throw IllegalArgumentException("Message sequence must be a signed 64-bit integer")
                },
                capability = json.getString("capability"),
                payload = json.getJSONObject("payload"),
                hopCount = json.getInt("hop_count"),
                visitedDevices = visited,
                payloadEncryption = json.getString("payload_encryption")
            ).takeIf { json.getInt("protocol") == PROTOCOL_VERSION }
        }.getOrNull()

        fun validationError(message: DeviceEnvelope, nowUnix: Long): String? {
            if (!isMessageId(message.messageId) || !isMessageId(message.idempotencyKey) ||
                !isDeviceId(message.sourceDeviceId) || !isDeviceId(message.targetDeviceId) ||
                message.sourceDeviceId == message.targetDeviceId) return "Invalid message or device identity"
            val expected = capabilityByType[message.type]
            if (expected == null || expected.first != message.capability || expected.second != message.kind) {
                return "Message type, kind or capability is not allowlisted"
            }
            if (message.createdAtUnix <= 0 || message.expiresAtUnix <= message.createdAtUnix ||
                message.createdAtUnix > nowUnix + 300 || message.expiresAtUnix <= nowUnix ||
                message.expiresAtUnix - message.createdAtUnix > MAX_TTL_SECONDS) return "Invalid or expired message time window"
            if (message.sequence <= 0) return "Invalid message sequence"
            if (message.payload.toString().toByteArray(Charsets.UTF_8).size !in 2..MAX_PAYLOAD_BYTES) {
                return "Payload is empty or exceeds 48 KiB"
            }
            if (message.payloadEncryption != TRANSPORT_TLS_ENCRYPTION) {
                return "Unsupported payload encryption mode"
            }
            if (message.hopCount !in 0..MAX_HOPS || message.visitedDevices.size > MAX_HOPS + 1 ||
                message.visitedDevices.any { !isDeviceId(it) || it == message.targetDeviceId } ||
                message.visitedDevices.distinct().size != message.visitedDevices.size ||
                message.visitedDevices.firstOrNull() != message.sourceDeviceId ||
                message.hopCount != message.visitedDevices.size - 1) return "Invalid or cyclic message route"
            return null
        }

        fun isDeviceId(value: String): Boolean = value.length in 1..128 &&
            value.all { it.isLetterOrDigit() || it == '-' || it == '_' || it == '.' }

        fun isMessageId(value: String): Boolean = runCatching {
            UUID.fromString(value).toString() == value.lowercase()
        }.getOrDefault(false)
    }
}

internal object DeviceGatewaySessionContract {
    fun isReady(
        json: JSONObject,
        localDeviceId: String,
        expectedGatewayNodeId: String
    ): Boolean {
        val nextSequenceIsValid = when (val rawSequence = json.opt("next_sequence")) {
            is Int -> rawSequence > 0
            is Long -> rawSequence > 0L
            else -> false
        }
        return json.optString("type") == "gateway.session.ready" &&
            json.optInt("protocol", -1) == DeviceEnvelope.PROTOCOL_VERSION &&
            json.optString("device_id") == localDeviceId &&
            json.optString("gateway_node_id") == expectedGatewayNodeId &&
            AvatarRelayClient.isValidSessionId(json.optString("session_id")) &&
            nextSequenceIsValid
    }
}

internal object GatewayRoutePlanner {
    fun orderedRoutes(routes: List<GatewayRoute>, requiredCapability: String): List<GatewayRoute> {
        val rank = mapOf(
            GatewayRouteRole.ORCHESTRATOR to 0,
            GatewayRouteRole.DIRECT_PEER to 1,
            GatewayRouteRole.RELAY to 2
        )
        return routes.filter {
            it.trusted && it.healthy && requiredCapability in it.capabilities &&
                validateWebSocketEndpoint(it.endpoint) == null && DeviceEnvelope.isDeviceId(it.deviceId)
        }.sortedWith(compareBy<GatewayRoute> { rank[it.role] ?: Int.MAX_VALUE }.thenBy { it.deviceId })
    }
}

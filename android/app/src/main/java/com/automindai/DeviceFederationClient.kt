package com.automindai

import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import okhttp3.WebSocket
import okhttp3.WebSocketListener
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledExecutorService
import java.util.concurrent.ScheduledFuture
import java.util.concurrent.TimeUnit

/**
 * Android peer client. It prefers the orchestrator but fails over to trusted
 * direct peers and then a relay. Route discovery and pairing are server-side
 * prerequisites; an endpoint is never trusted merely because it was discovered.
 */
internal class DeviceFederationClient(
    private val onState: (String) -> Unit,
    private val onMessage: (String) -> Unit,
    private val onError: (String) -> Unit
) {
    private val client = OkHttpClient.Builder()
        .connectTimeout(6, TimeUnit.SECONDS)
        .readTimeout(0, TimeUnit.MILLISECONDS)
        .pingInterval(20, TimeUnit.SECONDS)
        .build()
    private val lock = Any()
    private val reconnectExecutor: ScheduledExecutorService = Executors.newSingleThreadScheduledExecutor { runnable ->
        Thread(runnable, "automindai-device-gateway-reconnect").apply { isDaemon = true }
    }
    private var reconnectFuture: ScheduledFuture<*>? = null
    private var reconnectAttempt = 0
    private var reconnectEnabled = false
    private var routes: List<GatewayRoute> = emptyList()
    private var routeIndex = 0
    private var token = ""
    private var deviceId = ""
    private var nextOutboundSequence = 1L
    private val lastInboundSequence = mutableMapOf<String, Long>()
    private val seenInboundMessageIds = LinkedHashSet<String>()
    private val seenInboundIdempotencyKeys = LinkedHashSet<String>()
    @Volatile private var socket: WebSocket? = null
    @Volatile private var sessionId: String? = null
    @Volatile private var connectedRole: GatewayRouteRole? = null

    fun connect(routes: List<GatewayRoute>, bearerToken: String, localDeviceId: String) {
        disconnect()
        if (!AvatarRelayClient.isValidBearerToken(bearerToken) || !DeviceEnvelope.isDeviceId(localDeviceId)) {
            onError("Device Gateway requires a valid pairing token and local device identity.")
            onState("Федеративная сеть не авторизована")
            return
        }
        val ordered = GatewayRoutePlanner.orderedRoutes(routes, "device.presence")
        if (ordered.isEmpty()) {
            onError("No trusted, healthy WSS gateway route with device.presence capability.")
            onState("Нет доступного маршрута")
            return
        }
        synchronized(lock) {
            this.routes = ordered
            routeIndex = 0
            token = bearerToken
            deviceId = localDeviceId
            reconnectEnabled = true
            reconnectAttempt = 0
            reconnectFuture?.cancel(false)
            reconnectFuture = null
        }
        connectNext()
    }

    private fun connectNext(previous: WebSocket? = null) {
        val candidate: GatewayRoute
        val currentToken: String
        val currentDevice: String
        synchronized(lock) {
            if (previous != null && socket !== previous) return
            if (previous != null) socket = null
            if (sessionId != null) return
            if (routeIndex >= routes.size) {
                scheduleReconnectLocked()
                onState("Нет доступных маршрутов AutoMindAI; повторное подключение запланировано")
                return
            }
            candidate = routes[routeIndex++]
            currentToken = token
            currentDevice = deviceId
        }
        val request = try {
            Request.Builder().url(candidate.endpoint.trim())
                .header("Authorization", "Bearer $currentToken")
                .header("X-AutoMindAI-Protocol", DeviceEnvelope.PROTOCOL_VERSION.toString())
                .header("X-AutoMindAI-Device", currentDevice)
                .build()
        } catch (_: IllegalArgumentException) {
            onError("Invalid Device Gateway endpoint.")
            connectNext()
            return
        }
        if (!request.url.isHttps) {
            onError("Device Gateway accepts WSS/TLS endpoints only.")
            connectNext()
            return
        }
        val created = client.newWebSocket(request, object : WebSocketListener() {
            override fun onOpen(webSocket: WebSocket, response: Response) {
                onState("TLS connected: ${candidate.role.name.lowercase()}; authenticating device…")
            }

            override fun onMessage(webSocket: WebSocket, text: String) {
                if (text.toByteArray(Charsets.UTF_8).size > MAX_MESSAGE_BYTES) {
                    failRoute(webSocket, "Device Gateway message exceeds 256 KiB.")
                    return
                }
                val json = runCatching { org.json.JSONObject(text) }.getOrNull()
                if (json == null) {
                    failRoute(webSocket, "Device Gateway returned invalid JSON.")
                    return
                }
                when (json.optString("type")) {
                    "gateway.session.ready" -> {
                        val valid = json.optInt("protocol", -1) == DeviceEnvelope.PROTOCOL_VERSION &&
                            json.optString("device_id") == currentDevice &&
                            AvatarRelayClient.isValidSessionId(json.optString("session_id"))
                        if (!valid) {
                            failRoute(webSocket, "Device Gateway identity or protocol mismatch.")
                            return
                        }
                        synchronized(lock) {
                            if (socket !== webSocket) return
                            val nextSequence = json.optLong("next_sequence", 0L)
                            if (nextSequence <= 0L) {
                                failRoute(webSocket, "Gateway did not provide a valid device sequence.")
                                return
                            }
                            sessionId = json.getString("session_id")
                            nextOutboundSequence = nextSequence
                            connectedRole = candidate.role
                            reconnectAttempt = 0
                            reconnectFuture?.cancel(false)
                            reconnectFuture = null
                        }
                        onState("AutoMindAI network connected via ${candidate.role.name.lowercase()}")
                    }
                    "gateway.error" -> onError(json.optString("message").take(MAX_ERROR_CHARS))
                    "gateway.session.closed" -> {
                        synchronized(lock) {
                            if (socket !== webSocket) return
                            socket = null
                            sessionId = null
                            connectedRole = null
                        }
                        webSocket.close(1000, "Gateway session closed")
                        connectNext()
                    }
                    "gateway.message" -> {
                        val activeSession = sessionId
                        val envelope = json.optJSONObject("message")?.let(DeviceEnvelope::fromJson)
                        if (activeSession == null || json.optString("session_id") != activeSession ||
                            envelope == null || envelope.targetDeviceId != currentDevice ||
                            DeviceEnvelope.validationError(envelope, System.currentTimeMillis() / 1000) != null) {
                            failRoute(webSocket, "Inbound message failed protocol, session, target or expiry validation.")
                            return
                        }
                        if (!acceptInbound(envelope)) {
                            onState("Повторное или устаревшее сообщение сети отброшено")
                            return
                        }
                        onMessage(envelope.toJson().toString())
                    }
                    "gateway.ack" -> {
                        if (sessionId == null || json.optString("session_id") != sessionId ||
                            !DeviceEnvelope.isMessageId(json.optString("message_id")) ||
                            json.optString("status") !in setOf("delivered", "duplicate", "queued", "offline", "denied") ||
                            json.optLong("next_sequence", 0L) <= 0L) {
                            failRoute(webSocket, "Invalid gateway acknowledgement.")
                            return
                        }
                        synchronized(lock) {
                            val serverNextSequence = json.getLong("next_sequence")
                            if (serverNextSequence > nextOutboundSequence) {
                                nextOutboundSequence = serverNextSequence
                            }
                        }
                        onState("Сообщение сети: ${json.optString("status").take(32)}")
                    }
                    "gateway.pong" -> Unit
                    else -> failRoute(webSocket, "Unknown Device Gateway message type.")
                }
            }

            override fun onClosed(webSocket: WebSocket, code: Int, reason: String) {
                val wasReady = synchronized(lock) {
                    if (socket !== webSocket) return
                    socket = null
                    val ready = sessionId != null
                    sessionId = null
                    connectedRole = null
                    ready
                }
                onState(if (wasReady) "Gateway route lost; trying the next trusted route" else "Gateway route failed; trying fallback")
                connectNext()
            }

            override fun onFailure(webSocket: WebSocket, t: Throwable, response: Response?) {
                val isCurrent = synchronized(lock) {
                    if (socket !== webSocket) return
                    val ready = sessionId != null
                    socket = null
                    sessionId = null
                    connectedRole = null
                    ready
                }
                onError(t.message ?: "Device Gateway connection failed.")
                onState(if (isCurrent) "Gateway route lost; trying the next trusted route" else "Gateway route failed; trying fallback")
                connectNext()
            }
        })
        synchronized(lock) {
            if (sessionId == null && socket == null) socket = created else created.cancel()
        }
        onState("Connecting to AutoMindAI network via ${candidate.role.name.lowercase()}…")
    }

    /** Retry all configured trusted routes with bounded exponential backoff. */
    private fun scheduleReconnectLocked() {
        if (!reconnectEnabled || routes.isEmpty() || reconnectFuture?.isDone == false) return
        val delayMillis = DeviceFederationReconnectPolicy.delayMillis(reconnectAttempt)
        reconnectAttempt = (reconnectAttempt + 1).coerceAtMost(DeviceFederationReconnectPolicy.MAX_ATTEMPT)
        reconnectFuture = reconnectExecutor.schedule({
            val shouldRetry = synchronized(lock) {
                reconnectFuture = null
                if (!reconnectEnabled || socket != null || sessionId != null || routes.isEmpty()) {
                    false
                } else {
                    routeIndex = 0
                    true
                }
            }
            if (shouldRetry) {
                onState("Повторное подключение к сети AutoMindAI…")
                connectNext()
            }
        }, delayMillis, TimeUnit.MILLISECONDS)
    }

    /** Builds and sends under one lock so concurrent modules cannot create sequence gaps. */
    fun sendWithSequence(
        buildMessage: (Long) -> DeviceEnvelope,
        nowUnix: Long = System.currentTimeMillis() / 1000
    ): Boolean = synchronized(lock) {
        val activeSession = sessionId ?: return@synchronized false
        val activeSocket = socket ?: return@synchronized false
        val sequence = nextOutboundSequence
        if (sequence <= 0L || sequence == Long.MAX_VALUE) return@synchronized false
        val message = buildMessage(sequence)
        if (message.sourceDeviceId != deviceId || message.sequence != sequence) {
            onError("Federated message source or sequence does not match this installation.")
            return@synchronized false
        }
        val validation = DeviceEnvelope.validationError(message, nowUnix)
        if (validation != null) {
            onError(validation)
            return@synchronized false
        }
        val payload = org.json.JSONObject().put("type", "gateway.message")
            .put("protocol", DeviceEnvelope.PROTOCOL_VERSION)
            .put("session_id", activeSession)
            .put("message", message.toJson()).toString()
        if (payload.toByteArray(Charsets.UTF_8).size > MAX_MESSAGE_BYTES) {
            onError("Federated message exceeds the Gateway frame limit.")
            return@synchronized false
        }
        if (!activeSocket.send(payload)) return@synchronized false
        nextOutboundSequence++
        true
    }

    fun isConnected(): Boolean = synchronized(lock) { sessionId != null && socket != null }

    private fun acceptInbound(message: DeviceEnvelope): Boolean = synchronized(lock) {
        val previous = lastInboundSequence[message.sourceDeviceId] ?: 0L
        if (message.sequence <= previous || message.messageId in seenInboundMessageIds ||
            message.idempotencyKey in seenInboundIdempotencyKeys) return@synchronized false
        lastInboundSequence[message.sourceDeviceId] = message.sequence
        seenInboundMessageIds.add(message.messageId)
        seenInboundIdempotencyKeys.add(message.idempotencyKey)
        while (seenInboundMessageIds.size > MAX_INBOUND_DEDUP_ENTRIES) {
            seenInboundMessageIds.remove(seenInboundMessageIds.first())
        }
        while (seenInboundIdempotencyKeys.size > MAX_INBOUND_DEDUP_ENTRIES) {
            seenInboundIdempotencyKeys.remove(seenInboundIdempotencyKeys.first())
        }
        true
    }

    /** All outbound messages share one allocator; callers cannot bypass sequence ordering. */
    fun send(message: DeviceEnvelope, nowUnix: Long = System.currentTimeMillis() / 1000): Boolean =
        sendWithSequence({ sequence -> message.copy(sequence = sequence) }, nowUnix)

    fun disconnect() {
        val old = synchronized(lock) {
            reconnectEnabled = false
            reconnectFuture?.cancel(false)
            reconnectFuture = null
            reconnectAttempt = 0
            routes = emptyList()
            routeIndex = 0
            sessionId = null
            connectedRole = null
            nextOutboundSequence = 1L
            token = ""
            deviceId = ""
            val active = socket
            socket = null
            active
        }
        old?.close(1000, "Device Gateway client disconnect")
        onState("Device Gateway disconnected")
    }

    fun shutdown() {
        disconnect()
        reconnectExecutor.shutdownNow()
        client.dispatcher.executorService.shutdown()
        client.connectionPool.evictAll()
        client.cache?.close()
    }

    private fun failRoute(webSocket: WebSocket, reason: String) {
        onError(reason)
        val shouldFallback = synchronized(lock) {
            if (socket !== webSocket) return
            socket = null
            sessionId = null
            connectedRole = null
            true
        }
        if (shouldFallback) {
            webSocket.close(1008, "Invalid gateway response")
            connectNext()
        }
    }

    companion object {
        const val MAX_MESSAGE_BYTES = 256 * 1024
        const val MAX_ERROR_CHARS = 256
        const val MAX_INBOUND_DEDUP_ENTRIES = 4096
    }
}

/** Pure bounded backoff policy shared by connection retries and unit tests. */
internal object DeviceFederationReconnectPolicy {
    const val INITIAL_DELAY_MS = 1_000L
    const val MAX_DELAY_MS = 30_000L
    const val MAX_ATTEMPT = 5

    fun delayMillis(attempt: Int): Long {
        val exponent = attempt.coerceIn(0, MAX_ATTEMPT)
        return (INITIAL_DELAY_MS * (1L shl exponent)).coerceAtMost(MAX_DELAY_MS)
    }
}

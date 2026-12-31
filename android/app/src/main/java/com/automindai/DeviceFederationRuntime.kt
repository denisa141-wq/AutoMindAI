package com.automindai

import androidx.work.Configuration

import android.content.Context
import android.os.Handler
import android.os.Looper
import com.automindai.ai.EncryptedAiSettings
import com.automindai.knowledge.KnowledgeFederationAdapter
import com.automindai.knowledge.KnowledgeNoteStore
import com.automindai.knowledge.MemorySyncWorkScheduler
import org.json.JSONObject
import java.util.UUID

/** Application-scoped owner of the single federated WebSocket client. */
internal class DeviceFederationRuntime(context: Context) {
    private val appContext = context.applicationContext
    private val identity = AndroidDeviceIdentity(appContext)
    private val settings = EncryptedAiSettings(appContext)
    private val routePreferences = appContext.getSharedPreferences(ROUTE_PREFERENCES, Context.MODE_PRIVATE)
    private val mainHandler = Handler(Looper.getMainLooper())
    private val eventBus = DeviceFederationEventBus()
    private val lock = Any()
    private val statusListeners = linkedMapOf<Long, (String) -> Unit>()
    private val errorListeners = linkedMapOf<Long, (String) -> Unit>()
    private var listenerId = 1L
    @Volatile private var lastStatus = "Федеративная сеть не подключена"

    private val client = DeviceFederationClient(
        onState = ::publishStatus,
        onMessage = { raw ->
            val envelope = runCatching { JSONObject(raw) }.getOrNull()?.let(DeviceEnvelope::fromJson)
            if (envelope != null) mainHandler.post { eventBus.publish(envelope) }
        },
        onError = ::publishError
    )

    fun subscribe(module: DeviceFederationModule, listener: (DeviceEnvelope) -> Unit): AutoCloseable =
        eventBus.subscribe(module, listener)

    fun observeStatus(listener: (String) -> Unit): AutoCloseable {
        val id = synchronized(lock) {
            val value = listenerId++
            statusListeners[value] = listener
            value
        }
        mainHandler.post { listener(lastStatus) }
        return AutoCloseable { synchronized(lock) { statusListeners.remove(id) } }
    }

    fun observeErrors(listener: (String) -> Unit): AutoCloseable {
        val id = synchronized(lock) {
            val value = listenerId++
            errorListeners[value] = listener
            value
        }
        return AutoCloseable { synchronized(lock) { errorListeners.remove(id) } }
    }

    fun connectFromStoredSettings(): Boolean {
        val token = runCatching { settings.readDeviceGatewayToken() }.getOrNull().orEmpty()
        val routes = configuredRoutes()
        if (token.isBlank() || routes.isEmpty()) return false
        connect(routes, token, identity.getOrCreate())
        return true
    }

    fun connect(routes: List<GatewayRoute>, bearerToken: String, localDeviceId: String = identity.getOrCreate()) {
        client.connect(routes, bearerToken, localDeviceId)
    }

    fun disconnect() = client.disconnect()

    fun shutdown() = client.shutdown()

    fun isConnected(): Boolean = client.isConnected()

    fun configuredTargetDeviceId(): String = routePreferences.getString(KEY_TARGET_DEVICE_ID, "")
        ?.trim().orEmpty().takeIf { DeviceEnvelope.isDeviceId(it) }.orEmpty()

    fun sendToConfiguredTarget(
        module: DeviceFederationModule,
        type: String,
        payload: JSONObject,
        ttlSeconds: Long = DEFAULT_TTL_SECONDS
    ): Boolean = send(module, configuredTargetDeviceId(), type, payload, ttlSeconds)

    fun send(
        module: DeviceFederationModule,
        targetDeviceId: String,
        type: String,
        payload: JSONObject,
        ttlSeconds: Long = DEFAULT_TTL_SECONDS
    ): Boolean {
        if (type !in module.outboundTypes || !DeviceEnvelope.isDeviceId(targetDeviceId) ||
            ttlSeconds !in 1L..DeviceEnvelope.MAX_TTL_SECONDS) return false
        val spec = messageSpec(type) ?: return false
        val source = identity.getOrCreate()
        val now = System.currentTimeMillis() / 1000
        return client.sendWithSequence(buildMessage = { sequence ->
            DeviceEnvelope(
                messageId = UUID.randomUUID().toString(),
                idempotencyKey = UUID.randomUUID().toString(),
                sourceDeviceId = source,
                targetDeviceId = targetDeviceId,
                kind = spec.first,
                type = type,
                createdAtUnix = now,
                expiresAtUnix = now + ttlSeconds,
                sequence = sequence,
                capability = spec.second,
                payload = JSONObject(payload.toString())
            )
        })
    }

    private fun configuredRoutes(): List<GatewayRoute> {
        val commonCapabilities = setOf("device.presence")
        return listOf(
            routePreferences.getString(KEY_ORCHESTRATOR_ENDPOINT, "").orEmpty() to
                routePreferences.getString(KEY_ORCHESTRATOR_ID, "").orEmpty(),
            routePreferences.getString(KEY_PEER_ENDPOINT, "").orEmpty() to
                routePreferences.getString(KEY_PEER_ID, "").orEmpty(),
            routePreferences.getString(KEY_RELAY_ENDPOINT, "").orEmpty() to
                routePreferences.getString(KEY_RELAY_ID, "").orEmpty()
        ).mapIndexedNotNull { index, pair ->
            val endpoint = pair.first.trim()
            val id = pair.second.trim()
            if (endpoint.isBlank() || id.isBlank()) null else GatewayRoute(
                endpoint = endpoint,
                role = when (index) {
                    0 -> GatewayRouteRole.ORCHESTRATOR
                    1 -> GatewayRouteRole.DIRECT_PEER
                    else -> GatewayRouteRole.RELAY
                },
                deviceId = id,
                trusted = true,
                healthy = true,
                capabilities = commonCapabilities
            )
        }
    }

    private fun publishStatus(value: String) {
        lastStatus = value.take(MAX_STATUS_CHARS)
        mainHandler.post {
            val targets = synchronized(lock) { statusListeners.values.toList() }
            targets.forEach { listener -> runCatching { listener(lastStatus) } }
        }
    }

    private fun publishError(value: String) {
        val safe = value.take(MAX_ERROR_CHARS)
        mainHandler.post {
            val targets = synchronized(lock) { errorListeners.values.toList() }
            targets.forEach { listener -> runCatching { listener(safe) } }
        }
    }

    private fun messageSpec(type: String): Pair<String, String>? = when (type) {
        "chat.message" -> "event" to "chat.exchange"
        "device.heartbeat", "device.capabilities", "service.health", "message.ack" -> "event" to "device.presence"
        "memory.note.upsert", "memory.note.tombstone" -> "event" to "memory.write"
        "memory.query" -> "request" to "memory.read"
        "avatar.state" -> "event" to "avatar.present"
        "speech.started", "speech.ended" -> "event" to "avatar.present"
        "model.infer.request" -> "request" to "model.infer"
        "model.infer.response" -> "response" to "model.infer"
        else -> null
    }

    companion object {
        const val ROUTE_PREFERENCES = "device_gateway_routes"
        const val KEY_ORCHESTRATOR_ENDPOINT = "orchestrator_endpoint"
        const val KEY_ORCHESTRATOR_ID = "orchestrator_id"
        const val KEY_PEER_ENDPOINT = "peer_endpoint"
        const val KEY_PEER_ID = "peer_id"
        const val KEY_RELAY_ENDPOINT = "relay_endpoint"
        const val KEY_RELAY_ID = "relay_id"
        const val KEY_TARGET_DEVICE_ID = "target_device_id"
        private const val DEFAULT_TTL_SECONDS = 600L
        private const val MAX_STATUS_CHARS = 256
        private const val MAX_ERROR_CHARS = 256
    }
}

class AutoMindAIApplication : android.app.Application(), Configuration.Provider {
    override val workManagerConfiguration: Configuration
        get() = Configuration.Builder()
            .setJobSchedulerJobIdRange(WORK_MANAGER_JOB_ID_MIN, WORK_MANAGER_JOB_ID_MAX)
            .build()

    companion object {
        // Keep WorkManager jobs separate from QwenModelInstallJobService.JOB_ID (7301).
        const val WORK_MANAGER_JOB_ID_MIN = 10_000
        const val WORK_MANAGER_JOB_ID_MAX = 19_999
    }

    internal lateinit var deviceFederation: DeviceFederationRuntime
        private set
    internal lateinit var knowledgeNoteStore: KnowledgeNoteStore
        private set
    internal lateinit var knowledgeFederation: KnowledgeFederationAdapter
        private set

    override fun onCreate() {
        super.onCreate()
        deviceFederation = DeviceFederationRuntime(this)
        knowledgeNoteStore = KnowledgeNoteStore(this)
        // Install persistent module consumers before restoring the network session.
        knowledgeFederation = KnowledgeFederationAdapter(this, deviceFederation, knowledgeNoteStore)
        MemorySyncWorkScheduler.onApplicationStart(this)
        // Reconnect only when a user has already paired and explicitly configured routes.
        deviceFederation.connectFromStoredSettings()
    }

    override fun onTerminate() {
        if (::knowledgeFederation.isInitialized) knowledgeFederation.close()
        if (::deviceFederation.isInitialized) deviceFederation.shutdown()
        super.onTerminate()
    }
}

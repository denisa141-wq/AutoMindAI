package com.automindai

/** Module boundaries for the shared installation transport. */
internal enum class DeviceFederationModule(val inboundTypes: Set<String>, val outboundTypes: Set<String>) {
    CHAT(setOf("chat.message"), setOf("chat.message")),
    KNOWLEDGE(
        setOf("memory.note.upsert", "memory.note.tombstone", "memory.query"),
        setOf("memory.note.upsert", "memory.note.tombstone", "memory.query")
    ),
    AVATAR(setOf("avatar.state"), setOf("avatar.state")),
    VOICE(setOf("speech.started", "speech.ended"), setOf("speech.started", "speech.ended")),
    MODEL(setOf("model.infer.request", "model.infer.response"), setOf("model.infer.request", "model.infer.response")),
    SYSTEM(setOf("device.heartbeat", "device.capabilities", "service.health", "message.ack"),
        setOf("device.heartbeat", "device.capabilities", "service.health", "message.ack")),
    AGENTS(
        setOf("agent.status", "agent.capabilities", "agent.knowledge.proposal", "agent.validation.result"),
        setOf("agent.status", "agent.capabilities", "agent.knowledge.proposal", "agent.validation.result")
    ),
    TRADING(
        setOf("trading.market.snapshot", "trading.signal", "trading.risk.decision", "trading.paper.fill"),
        setOf("trading.market.snapshot", "trading.signal", "trading.risk.decision", "trading.paper.fill")
    )
}

/** A message can only reach modules explicitly authorized for its protocol type. */
internal class DeviceFederationEventBus {
    private val lock = Any()
    private val listeners = mutableMapOf<DeviceFederationModule, LinkedHashMap<Long, (DeviceEnvelope) -> Unit>>()
    private var nextId = 1L

    fun subscribe(module: DeviceFederationModule, listener: (DeviceEnvelope) -> Unit): AutoCloseable {
        val id = synchronized(lock) {
            val assigned = nextId++
            listeners.getOrPut(module) { linkedMapOf() }[assigned] = listener
            assigned
        }
        return AutoCloseable {
            synchronized(lock) { listeners[module]?.remove(id) }
        }
    }

    fun publish(message: DeviceEnvelope) {
        val targets = synchronized(lock) {
            listeners.filterKeys { message.type in it.inboundTypes }
                .values.flatMap { it.values.toList() }
        }
        targets.forEach { listener -> runCatching { listener(message) } }
    }
}

package com.automindai

import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class DeviceFederationEventBusTest {
    private fun event(type: String) = DeviceEnvelope(
        messageId = "00000000-0000-4000-8000-000000000001",
        idempotencyKey = "00000000-0000-4000-8000-000000000002",
        sourceDeviceId = "remote-device",
        targetDeviceId = "local-device",
        kind = when (type) {
            "memory.query", "model.infer.request" -> "request"
            "model.infer.response" -> "response"
            "message.ack" -> "ack"
            else -> "event"
        },
        type = type,
        createdAtUnix = 1000,
        expiresAtUnix = 1600,
        sequence = 1,
        capability = when (type) {
            "chat.message" -> "chat.exchange"
            "memory.note.upsert", "memory.note.tombstone" -> "memory.write"
            "memory.query" -> "memory.read"
            "avatar.state", "speech.started", "speech.ended" -> "avatar.present"
            "model.infer.request", "model.infer.response" -> "model.infer"
            "agent.status", "agent.capabilities", "agent.knowledge.proposal", "agent.validation.result" -> "agent.collaboration"
            "trading.market.snapshot", "trading.signal", "trading.risk.decision", "trading.paper.fill" -> "trading.paper"
            else -> "device.presence"
        },
        payload = JSONObject().put("text", "hello")
    )

    @Test
    fun routesChatOnlyToChatSubscribers() {
        val bus = DeviceFederationEventBus()
        var chatCount = 0
        var knowledgeCount = 0
        bus.subscribe(DeviceFederationModule.CHAT) { chatCount++ }
        bus.subscribe(DeviceFederationModule.KNOWLEDGE) { knowledgeCount++ }
        bus.publish(event("chat.message"))
        assertEquals(1, chatCount)
        assertEquals(0, knowledgeCount)
    }

    @Test
    fun routesKnowledgeAvatarVoiceAndModelEventsToTheirOwnModules() {
        val bus = DeviceFederationEventBus()
        val counts = DeviceFederationModule.values().associateWith { 0 }.toMutableMap()
        DeviceFederationModule.values().forEach { module -> bus.subscribe(module) { counts[module] = counts.getValue(module) + 1 } }
        bus.publish(event("memory.note.upsert"))
        bus.publish(event("avatar.state"))
        bus.publish(event("speech.started"))
        bus.publish(event("model.infer.request"))
        assertEquals(1, counts.getValue(DeviceFederationModule.KNOWLEDGE))
        assertEquals(1, counts.getValue(DeviceFederationModule.AVATAR))
        assertEquals(1, counts.getValue(DeviceFederationModule.VOICE))
        assertEquals(1, counts.getValue(DeviceFederationModule.MODEL))
        assertEquals(0, counts.getValue(DeviceFederationModule.CHAT))
    }

    @Test
    fun routesAgentAndTradingEventsOnlyToTheirDedicatedModules() {
        val bus = DeviceFederationEventBus()
        val counts = DeviceFederationModule.values().associateWith { 0 }.toMutableMap()
        DeviceFederationModule.values().forEach { module ->
            bus.subscribe(module) { counts[module] = counts.getValue(module) + 1 }
        }
        bus.publish(event("agent.status"))
        bus.publish(event("agent.knowledge.proposal"))
        bus.publish(event("trading.signal"))
        bus.publish(event("trading.paper.fill"))
        assertEquals(2, counts.getValue(DeviceFederationModule.AGENTS))
        assertEquals(2, counts.getValue(DeviceFederationModule.TRADING))
        assertEquals(0, counts.getValue(DeviceFederationModule.CHAT))
        assertEquals(0, counts.getValue(DeviceFederationModule.KNOWLEDGE))
        assertEquals(0, counts.getValue(DeviceFederationModule.MODEL))
    }

    @Test
    fun subscriptionCanBeClosedAndModuleOutboundAllowlistIsEnforced() {
        val bus = DeviceFederationEventBus()
        var count = 0
        val subscription = bus.subscribe(DeviceFederationModule.CHAT) { count++ }
        bus.publish(event("chat.message"))
        subscription.close()
        bus.publish(event("chat.message"))
        assertEquals(1, count)
        assertTrue("chat.message" in DeviceFederationModule.CHAT.outboundTypes)
        assertFalse("memory.note.upsert" in DeviceFederationModule.CHAT.outboundTypes)
        assertTrue("memory.note.upsert" in DeviceFederationModule.KNOWLEDGE.outboundTypes)
    }
}

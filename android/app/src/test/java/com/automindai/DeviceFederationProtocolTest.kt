package com.automindai

import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class DeviceFederationProtocolTest {
    private fun message() = DeviceEnvelope(
        messageId = "00000000-0000-4000-8000-000000000001",
        idempotencyKey = "00000000-0000-4000-8000-000000000002",
        sourceDeviceId = "android-primary",
        targetDeviceId = "desktop-pc",
        kind = "event",
        type = "chat.message",
        createdAtUnix = 1000,
        expiresAtUnix = 2000,
        sequence = 1,
        capability = "chat.exchange",
        payload = JSONObject().put("text", "hello")
    )

    @Test
    fun validatesWellFormedMessageAndSerializesStableEnvelope() {
        val value = message()
        assertNull(DeviceEnvelope.validationError(value, 1500))
        val json = value.toJson()
        assertEquals(1, json.getInt("protocol"))
        assertEquals("android-primary", json.getString("source_device_id"))
        assertEquals("desktop-pc", json.getString("target_device_id"))
        assertEquals("chat.exchange", json.getString("capability"))
        assertEquals("transport-tls-v1", json.getString("payload_encryption"))
        val decoded = DeviceEnvelope.fromJson(json)
        assertEquals(value.messageId, decoded?.messageId)
        assertEquals(value.targetDeviceId, decoded?.targetDeviceId)
        assertEquals(value.payload.toString(), decoded?.payload?.toString())
    }

    @Test
    fun rejectsUnknownCommandsAndCapabilityEscalation() {
        assertTrue(DeviceEnvelope.validationError(message().copy(type = "shell.exec"), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(capability = "ecu.write"), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(kind = "request"), 1500) != null)
    }

    @Test
    fun acceptsAgentCollaborationAndPaperTradingEventsWithExactCapabilities() {
        val events = listOf(
            "agent.status" to "agent.collaboration",
            "agent.capabilities" to "agent.collaboration",
            "agent.knowledge.proposal" to "agent.collaboration",
            "agent.validation.result" to "agent.collaboration",
            "trading.market.snapshot" to "trading.paper",
            "trading.signal" to "trading.paper",
            "trading.risk.decision" to "trading.paper",
            "trading.paper.fill" to "trading.paper"
        )
        events.forEach { (type, capability) ->
            assertNull(DeviceEnvelope.validationError(
                message().copy(type = type, capability = capability), 1500
            ))
            assertTrue(DeviceEnvelope.validationError(
                message().copy(type = type, capability = "device.presence"), 1500
            ) != null)
            assertTrue(DeviceEnvelope.validationError(
                message().copy(type = type, capability = capability, kind = "request"), 1500
            ) != null)
        }
    }

    @Test
    fun rejectsExpiredOversizedAndCyclicMessages() {
        assertTrue(DeviceEnvelope.validationError(message().copy(expiresAtUnix = 1500), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(expiresAtUnix = 1000 + 25 * 60 * 60), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(sequence = 0), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(visitedDevices = listOf("android-primary", "desktop-pc")), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(visitedDevices = listOf("android-primary", "relay", "relay")), 1500) != null)
        val huge = JSONObject().put("data", "x".repeat(DeviceEnvelope.MAX_PAYLOAD_BYTES))
        assertTrue(DeviceEnvelope.validationError(message().copy(payload = huge), 1500) != null)
    }

    @Test
    fun androidProtocolLimitsMatchDeviceGatewayServerFrameContract() {
        assertEquals(48 * 1024, DeviceEnvelope.MAX_PAYLOAD_BYTES)
        assertEquals(64 * 1024, DeviceFederationClient.MAX_MESSAGE_BYTES)

        val allowed = JSONObject().put(
            "data",
            "x".repeat(DeviceEnvelope.MAX_PAYLOAD_BYTES - 32)
        )
        assertNull(DeviceEnvelope.validationError(message().copy(payload = allowed), 1500))

        val oversized = JSONObject().put(
            "data",
            "x".repeat(DeviceEnvelope.MAX_PAYLOAD_BYTES)
        )
        assertEquals(
            "Payload is empty or exceeds 48 KiB",
            DeviceEnvelope.validationError(message().copy(payload = oversized), 1500)
        )
    }

    @Test
    fun rejectsSequenceValuesOutsideSigned64BitWhenDecoding() {
        val overflow = JSONObject(
            message().toJson().toString().replace(
                "\"sequence\":1",
                "\"sequence\":9223372036854775808"
            )
        )
        assertNull(DeviceEnvelope.fromJson(overflow))
    }

    @Test
    fun gatewayReadyRejectsSequenceValuesOutsideSigned64Bit() {
        val ready = JSONObject()
            .put("type", "gateway.session.ready")
            .put("protocol", DeviceEnvelope.PROTOCOL_VERSION)
            .put("session_id", "gateway-session-01")
            .put("device_id", "android-primary")
            .put("gateway_node_id", "gateway-main")
            .put("next_sequence", 1L)
        val overflow = JSONObject(
            ready.toString().replace(
                "\"next_sequence\":1",
                "\"next_sequence\":9223372036854775808"
            )
        )
        assertFalse(DeviceGatewaySessionContract.isReady(overflow, "android-primary", "gateway-main"))
    }

    @Test
    fun rejectsInvalidIdentityAndEncryptionMode() {
        assertTrue(DeviceEnvelope.validationError(message().copy(targetDeviceId = "bad/peer"), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(payloadEncryption = "none"), 1500) != null)
        assertTrue(DeviceEnvelope.validationError(message().copy(payloadEncryption = "e2e-v1"), 1500) != null)
        assertFalse(DeviceEnvelope.isDeviceId("../other"))
    }

    @Test
    fun gatewayReadyMustMatchTheConfiguredGatewayAndLocalDeviceIdentity() {
        val ready = JSONObject()
            .put("type", "gateway.session.ready")
            .put("protocol", DeviceEnvelope.PROTOCOL_VERSION)
            .put("session_id", "gateway-session-01")
            .put("device_id", "android-primary")
            .put("gateway_node_id", "gateway-main")
            .put("next_sequence", 1L)

        assertTrue(DeviceGatewaySessionContract.isReady(ready, "android-primary", "gateway-main"))
        assertFalse(DeviceGatewaySessionContract.isReady(ready, "android-primary", "gateway-other"))
        assertFalse(DeviceGatewaySessionContract.isReady(ready, "android-other", "gateway-main"))
        assertFalse(
            DeviceGatewaySessionContract.isReady(
                JSONObject(ready.toString()).put("gateway_node_id", ""),
                "android-primary",
                "gateway-main"
            )
        )
    }

    @Test
    fun routePlannerPrefersOrchestratorThenDirectPeerThenRelay() {
        val routes = listOf(
            GatewayRoute("wss://relay.example/ws", GatewayRouteRole.RELAY, "relay", true, true, setOf("device.presence")),
            GatewayRoute("wss://peer.example/ws", GatewayRouteRole.DIRECT_PEER, "peer", true, true, setOf("device.presence")),
            GatewayRoute("wss://agent.example/ws", GatewayRouteRole.ORCHESTRATOR, "agent", true, true, setOf("device.presence"))
        )
        assertEquals(GatewayRouteRole.ORCHESTRATOR, GatewayRoutePlanner.orderedRoutes(routes, "device.presence").first().role)
        assertEquals(GatewayRouteRole.DIRECT_PEER, GatewayRoutePlanner.orderedRoutes(routes.filter { it.role != GatewayRouteRole.ORCHESTRATOR }, "device.presence").first().role)
        assertEquals(GatewayRouteRole.RELAY, GatewayRoutePlanner.orderedRoutes(routes.filter { it.role == GatewayRouteRole.RELAY }, "device.presence").first().role)
    }

    @Test
    fun routePlannerRejectsUntrustedUnhealthyAndNonTlsRoutes() {
        val routes = listOf(
            GatewayRoute("wss://untrusted.example/ws", GatewayRouteRole.ORCHESTRATOR, "agent", false, true, setOf("device.presence")),
            GatewayRoute("wss://offline.example/ws", GatewayRouteRole.DIRECT_PEER, "peer", true, false, setOf("device.presence")),
            GatewayRoute("ws://plain.example/ws", GatewayRouteRole.RELAY, "relay", true, true, setOf("device.presence"))
        )
        assertTrue(GatewayRoutePlanner.orderedRoutes(routes, "device.presence").isEmpty())
    }
}

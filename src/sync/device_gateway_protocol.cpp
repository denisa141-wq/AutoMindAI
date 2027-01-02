#include "sync/device_gateway_protocol.hpp"

#include <algorithm>
#include <cctype>
#include <limits>

namespace automind::sync {
namespace {
bool safe_id(const std::string& value) noexcept {
    return !value.empty() && value.size() <= 128U &&
        std::all_of(value.begin(), value.end(), [](unsigned char ch) {
            return std::isalnum(ch) != 0 || ch == '-' || ch == '_' || ch == '.';
        });
}
bool uuid(const std::string& value) noexcept {
    if (value.size() != 36U) return false;
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (i == 8U || i == 13U || i == 18U || i == 23U) {
            if (value[i] != '-') return false;
        } else if (std::isxdigit(static_cast<unsigned char>(value[i])) == 0) {
            return false;
        }
    }
    return true;
}
bool known_pair(const std::string& type, const std::string& capability,
                const std::string& kind) noexcept {
    if (kind != "event" && kind != "request" && kind != "response" && kind != "ack")
        return false;
    if (type == "chat.message") return capability == "chat.exchange" && kind == "event";
    if (type == "device.heartbeat" || type == "device.capabilities" ||
        type == "service.health") return capability == "device.presence" && kind == "event";
    if (type == "memory.note.upsert" || type == "memory.note.tombstone")
        return capability == "memory.write" && kind == "event";
    if (type == "memory.query") return capability == "memory.read" && kind == "request";
    if (type == "avatar.state" || type == "speech.started" || type == "speech.ended")
        return capability == "avatar.present" && kind == "event";
    if (type == "model.infer.request") return capability == "model.infer" && kind == "request";
    if (type == "model.infer.response") return capability == "model.infer" && kind == "response";
    if (type == "message.ack") return capability == "device.presence" && kind == "ack";
    if (type == "agent.status" || type == "agent.capabilities" ||
        type == "agent.knowledge.proposal" || type == "agent.validation.result")
        return capability == "agent.collaboration" && kind == "event";
    if (type == "trading.market.snapshot" || type == "trading.signal" ||
        type == "trading.risk.decision" || type == "trading.paper.fill")
        return capability == "trading.paper" && kind == "event";
    return false;
}
DeviceMessageValidation invalid(DeviceMessageStatus status, const char* reason) noexcept {
    return {status, reason};
}
} // namespace

DeviceMessageValidation validate_device_message(
    const DeviceMessage& message, std::int64_t now_unix,
    bool transport_secure, bool source_authenticated,
    bool capability_authorized) noexcept {
    if (message.protocol != kDeviceGatewayProtocolVersion)
        return invalid(DeviceMessageStatus::UnsupportedProtocol, "Unsupported device gateway protocol");
    if (!uuid(message.message_id) || !uuid(message.idempotency_key) ||
        !safe_id(message.source_device_id) || !safe_id(message.target_device_id) ||
        message.source_device_id == message.target_device_id)
        return invalid(DeviceMessageStatus::InvalidIdentifier, "Invalid message or device identifier");
    if (!known_pair(message.type, message.capability, message.kind))
        return invalid(DeviceMessageStatus::InvalidKindOrType, "Message type, kind or capability is not allowlisted");
    if (message.created_at_unix <= 0 || message.expires_at_unix <= message.created_at_unix ||
        now_unix <= 0 || message.created_at_unix > now_unix + 300 ||
        message.expires_at_unix <= now_unix ||
        message.expires_at_unix - message.created_at_unix > kDeviceGatewayMaxTtlSeconds)
        return invalid(DeviceMessageStatus::InvalidTimestamp, "Message is expired or has an invalid time window");
    if (message.sequence == 0U || message.sequence > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
        return invalid(DeviceMessageStatus::InvalidSequence, "Message sequence is invalid");
    if (message.payload_json.empty() || message.payload_json.size() > kDeviceGatewayMaxPayloadBytes)
        return invalid(DeviceMessageStatus::PayloadTooLarge, "Payload is empty or exceeds 48 KiB");
    if (!transport_secure || message.payload_encryption != "transport-tls-v1")
        return invalid(DeviceMessageStatus::InsecureTransport, "A secure transport and declared encryption mode are required");
    if (!source_authenticated)
        return invalid(DeviceMessageStatus::UnauthenticatedSource, "Source device is not authenticated");
    if (!capability_authorized)
        return invalid(DeviceMessageStatus::CapabilityDenied, "Source device lacks the requested capability");
    if (message.hop_count > kDeviceGatewayMaxHops ||
        message.visited_devices.size() > kDeviceGatewayMaxHops + 1U)
        return invalid(DeviceMessageStatus::InvalidRoute, "Message route exceeds the hop limit");
    for (std::size_t i = 0; i < message.visited_devices.size(); ++i) {
        const auto& device = message.visited_devices[i];
        if (!safe_id(device) || device == message.target_device_id ||
            std::find(message.visited_devices.begin(), message.visited_devices.begin() + static_cast<std::ptrdiff_t>(i), device) !=
                message.visited_devices.begin() + static_cast<std::ptrdiff_t>(i))
            return invalid(DeviceMessageStatus::InvalidRoute, "Message route contains an invalid or repeated device");
    }
    if (message.visited_devices.empty() || message.visited_devices.front() != message.source_device_id ||
        message.hop_count != message.visited_devices.size() - 1U)
        return invalid(DeviceMessageStatus::InvalidRoute, "Route must begin at the source and match the hop count");
    return {DeviceMessageStatus::Accepted, "Accepted"};
}

GatewayRouteDecision choose_gateway_route(
    const std::vector<GatewayRouteCandidate>& candidates,
    const std::string& target_device_id,
    const std::vector<std::string>& visited_devices) {
    if (!safe_id(target_device_id))
        return {GatewayRouteKind::Unavailable, {}, "Target device identifier is invalid"};
    constexpr GatewayRouteKind preference[] = {
        GatewayRouteKind::Orchestrator,
        GatewayRouteKind::DirectPeer,
        GatewayRouteKind::Relay
    };
    for (const auto kind : preference) {
        for (const auto& candidate : candidates) {
            if (candidate.kind != kind || candidate.health != GatewayRouteHealth::Healthy ||
                !candidate.supports_protocol_v1 || !candidate.has_required_capability ||
                !candidate.explicitly_trusted || !safe_id(candidate.device_id) ||
                std::find(visited_devices.begin(), visited_devices.end(), candidate.device_id) != visited_devices.end())
                continue;
            return {kind, candidate.device_id, kind == GatewayRouteKind::Orchestrator
                ? "Preferred orchestrator route" : kind == GatewayRouteKind::DirectPeer
                ? "Direct trusted peer fallback" : "Trusted relay fallback"};
        }
    }
    return {GatewayRouteKind::DurableQueue, {}, "No live route; persist to the durable outbox"};
}
} // namespace automind::sync


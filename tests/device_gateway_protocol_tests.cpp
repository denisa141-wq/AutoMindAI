#include "sync/device_gateway_protocol.hpp"

#include <cassert>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace automind::sync;

namespace {
DeviceMessage valid_message() {
    DeviceMessage message;
    message.message_id = "00000000-0000-4000-8000-000000000001";
    message.idempotency_key = "00000000-0000-4000-8000-000000000002";
    message.source_device_id = "android-primary";
    message.target_device_id = "desktop-pc";
    message.kind = "event";
    message.type = "chat.message";
    message.created_at_unix = 1000;
    message.expires_at_unix = 2000;
    message.sequence = 1;
    message.capability = "chat.exchange";
    message.payload_json = R"({"text":"hello"})";
    message.visited_devices = {"android-primary"};
    return message;
}
}

int main() {
    auto message = valid_message();
    assert(validate_device_message(message, 1500, true, true, true));
    assert(validate_device_message(message, 1500, false, true, true).status == DeviceMessageStatus::InsecureTransport);
    assert(validate_device_message(message, 1500, true, false, true).status == DeviceMessageStatus::UnauthenticatedSource);
    assert(validate_device_message(message, 1500, true, true, false).status == DeviceMessageStatus::CapabilityDenied);

    auto invalid_message = message;
    invalid_message.protocol = 2;
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::UnsupportedProtocol);
    invalid_message = message;
    invalid_message.type = "shell.exec";
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::InvalidKindOrType);
    invalid_message = message;
    invalid_message.capability = "ecu.write";
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::InvalidKindOrType);

    const std::vector<std::pair<std::string, std::string>> new_agent_events{
        {"agent.status", "agent.collaboration"},
        {"agent.capabilities", "agent.collaboration"},
        {"agent.knowledge.proposal", "agent.collaboration"},
        {"agent.validation.result", "agent.collaboration"},
        {"trading.market.snapshot", "trading.paper"},
        {"trading.signal", "trading.paper"},
        {"trading.risk.decision", "trading.paper"},
        {"trading.paper.fill", "trading.paper"}
    };
    for (const auto& [type, capability] : new_agent_events) {
        auto typed = message;
        typed.type = type;
        typed.capability = capability;
        assert(validate_device_message(typed, 1500, true, true, true));
        typed.kind = "request";
        assert(validate_device_message(typed, 1500, true, true, true).status ==
               DeviceMessageStatus::InvalidKindOrType);
    }
    invalid_message = message;
    invalid_message.sequence = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1U;
    assert(validate_device_message(invalid_message, 1500, true, true, true).status ==
           DeviceMessageStatus::InvalidSequence);
    invalid_message = message;
    invalid_message.expires_at_unix = 1500;
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::InvalidTimestamp);
    invalid_message = message;
    invalid_message.payload_json.assign(kDeviceGatewayMaxPayloadBytes + 1U, 'x');
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::PayloadTooLarge);
    invalid_message = message;
    invalid_message.payload_encryption = "e2e-v1"; // E2E is not enabled in protocol v1 yet.
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::InsecureTransport);
    invalid_message = message;
    invalid_message.visited_devices = {"android-primary", "desktop-pc"};
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::InvalidRoute);
    invalid_message = message;
    invalid_message.visited_devices = {"android-primary", "server", "server"};
    assert(validate_device_message(invalid_message, 1500, true, true, true).status == DeviceMessageStatus::InvalidRoute);

    std::vector<GatewayRouteCandidate> routes{
        {GatewayRouteKind::Relay, GatewayRouteHealth::Healthy, "relay-1", true, true, true},
        {GatewayRouteKind::DirectPeer, GatewayRouteHealth::Healthy, "desktop-pc", true, true, true},
        {GatewayRouteKind::Orchestrator, GatewayRouteHealth::Healthy, "devagent", true, true, true}
    };
    auto decision = choose_gateway_route(routes, "desktop-pc");
    assert(decision.kind == GatewayRouteKind::Orchestrator && decision.device_id == "devagent");
    routes[2].health = GatewayRouteHealth::Offline;
    decision = choose_gateway_route(routes, "desktop-pc");
    assert(decision.kind == GatewayRouteKind::DirectPeer && decision.device_id == "desktop-pc");
    routes[1].explicitly_trusted = false;
    decision = choose_gateway_route(routes, "desktop-pc");
    assert(decision.kind == GatewayRouteKind::Relay && decision.device_id == "relay-1");
    routes[0].has_required_capability = false;
    decision = choose_gateway_route(routes, "desktop-pc");
    assert(decision.kind == GatewayRouteKind::DurableQueue);
    decision = choose_gateway_route(routes, "bad/target");
    assert(decision.kind == GatewayRouteKind::Unavailable);
}

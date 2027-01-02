#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace automind::sync {

inline constexpr std::uint32_t kDeviceGatewayProtocolVersion = 1;
inline constexpr std::size_t kDeviceGatewayMaxPayloadBytes = 48U * 1024U;
inline constexpr std::uint32_t kDeviceGatewayMaxTtlSeconds = 24U * 60U * 60U;
inline constexpr std::uint8_t kDeviceGatewayMaxHops = 4U;

struct DeviceMessage final {
    std::uint32_t protocol{kDeviceGatewayProtocolVersion};
    std::string message_id;
    std::string idempotency_key;
    std::string source_device_id;
    std::string target_device_id;
    std::string kind;
    std::string type;
    std::int64_t created_at_unix{0};
    std::int64_t expires_at_unix{0};
    std::uint64_t sequence{0};
    std::string capability;
    std::string payload_encryption{"transport-tls-v1"};
    std::string payload_json;
    std::uint8_t hop_count{0};
    std::vector<std::string> visited_devices;
};

enum class DeviceMessageStatus {
    Accepted,
    UnsupportedProtocol,
    InvalidIdentifier,
    InvalidKindOrType,
    CapabilityMismatch,
    InvalidTimestamp,
    InvalidSequence,
    PayloadTooLarge,
    InsecureTransport,
    UnauthenticatedSource,
    CapabilityDenied,
    InvalidRoute
};

struct DeviceMessageValidation final {
    DeviceMessageStatus status{DeviceMessageStatus::InvalidIdentifier};
    const char* reason{"Invalid message"};
    [[nodiscard]] explicit operator bool() const noexcept {
        return status == DeviceMessageStatus::Accepted;
    }
};

// The caller must pass the result of the transport's TLS and identity checks.
// This function never authenticates a device or decrypts a payload itself.
[[nodiscard]] DeviceMessageValidation validate_device_message(
    const DeviceMessage& message, std::int64_t now_unix,
    bool transport_secure, bool source_authenticated,
    bool capability_authorized) noexcept;

enum class GatewayRouteKind { Orchestrator, DirectPeer, Relay, DurableQueue, Unavailable };
enum class GatewayRouteHealth { Healthy, Degraded, Offline, Unauthorized };

struct GatewayRouteCandidate final {
    GatewayRouteKind kind{GatewayRouteKind::Unavailable};
    GatewayRouteHealth health{GatewayRouteHealth::Offline};
    std::string device_id;
    bool supports_protocol_v1{false};
    bool has_required_capability{false};
    bool explicitly_trusted{false};
};

struct GatewayRouteDecision final {
    GatewayRouteKind kind{GatewayRouteKind::Unavailable};
    std::string device_id;
    const char* reason{"No authorized route is available"};
};

// Deterministic preference: orchestrator -> direct peer -> relay -> durable queue.
// Route availability never grants permissions; every candidate must already be trusted.
[[nodiscard]] GatewayRouteDecision choose_gateway_route(
    const std::vector<GatewayRouteCandidate>& candidates,
    const std::string& target_device_id,
    const std::vector<std::string>& visited_devices = {});

} // namespace automind::sync


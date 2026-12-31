# AutoMindAI local service discovery and federated agent access

Protocol proposal: service discovery v1
Service type: _automindai._tcp.local.
Transport label: tls-v1

## Discovery record

DNS-SD TXT properties:
- device_id: stable device identity, not a display name;
- role: core, developer, trading, assistant, worker or android;
- protocol: integer protocol version;
- capabilities: comma-separated bounded capability names;
- transport: tls-v1;
- tls_sha256: SHA-256 fingerprint of the endpoint TLS certificate.

The service is announced only when a TLS listener is already active. A service
without a real listener must not publish a fake or guessed port. TXT properties
are public metadata and must never contain tokens, passwords, private keys,
personal data or trading account credentials.

## Startup sequence

1. Agent starts its local adapter and browses for the service type.
2. Results are bounded, deduplicated by device_id and treated as untrusted.
3. The agent checks protocol version, endpoint metadata and certificate fingerprint.
4. Unknown peers remain PairingRequired. A known device with a changed fingerprint
   is rejected and raised as a security event.
5. A trusted peer still receives only capabilities explicitly present in its trust
   record. Discovery does not grant filesystem, shell, training or trading rights.
6. Once the peer is authenticated, the existing Device Gateway route policy chooses
   orchestrator, direct peer, relay or durable outbox. The orchestrator is preferred,
   never a single point of failure.

## Local and remote paths

mDNS is a link-local discovery mechanism; it is not an internet-wide directory and
does not cross ordinary router boundaries without explicit multicast forwarding.
For the same host, prefer the existing local IPC/Binder path. For a trusted node on
the same LAN, use the discovered TLS endpoint. For remote installations, use the
existing configured federation/bootstrap or authenticated relay path. Durable
outbox/retry remains available while every network route is offline.

Android must use the platform NSD/NsdManager implementation for this same record
contract. The mdns-sd Rust library is for supported desktop/server targets and must
not be put into the Android APK as though it were a portable Android adapter.

## Current implementation boundary

The existing Python Device Gateway now has an opt-in DNS-SD/mDNS publisher. It
announces only its actual WSS endpoint, private LAN IPv4 addresses, stable node ID,
capabilities, fixed WebSocket path and SHA-256 leaf-certificate fingerprint.
Publication is disabled by default and is tied to the FastAPI lifespan.

The Rust workspace contains a bounded mDNS browser and exact
ID/fingerprint/capability trust checks. It can display the discovered WSS endpoint,
but it does not yet persist pairing state, pin/verify the live TLS peer or connect
to the gateway. Android NsdManager and DevAgent discovery/client adapters remain
integration work; until those clients are connected to the existing Device Gateway,
only the Rust trading-agent startup performs a discovery scan.

## Shared contract

The language-neutral JSON contract is stored in
protocol/agent_discovery/v1/service-advertisement.schema.json. TXT record values
must map to the same fields and limits. Rust, C++/Qt and Android/Kotlin adapters
must pass the same contract tests before they are enabled together.

The browser queue is bounded. Invalid TXT data is dropped. Multiple announcements
for the same device ID are compared; conflicting role/endpoint/fingerprint data
is surfaced as an identity conflict rather than silently trusting the last record.
A trusted fingerprint cannot be silently replaced in the in-memory trust store.

## Existing local companion is not a general agent gateway

The current Qt CompanionServer binds a non-TLS WebSocket listener to 127.0.0.1
on an ephemeral port, accepts one companion process, and authenticates it with a
per-launch token passed through that process environment. It is intentionally
loopback-only and currently serves the Unreal/avatar companion path. It must not
be advertised over mDNS, reused as a multi-agent listener, or modified in place
to attach the trading and developer agents: doing so could weaken its local-only
boundary or break the existing single-companion lifecycle.

The Android DeviceFederationClient is the WSS transport client. It accepts
configured routes and pairing credentials; local service browsing is performed by
the separate LocalGatewayDiscovery adapter using Android NsdManager.
The existing Python Device Gateway is already the versioned multi-client relay with
per-device pairing, target authorization, capability allowlists, bounded message
size, rate limits, sequence validation and idempotency. The new mDNS publisher makes
its endpoint discoverable but does not bypass those checks. Android resolves the service and reports candidates to the runtime; it does not
inject a route. DevAgent still needs its own native discovery adapter. Both clients
must map a candidate to an already paired/trusted route before any WSS use.
The existing avatar CompanionServer remains a separate loopback-only process channel.

The mDNS publisher is opt-in. If it is disabled, if no private LAN address is
configured, if multicast is blocked, or if the gateway is not deployed with its
identity provider and TLS certificate, a scan can legitimately return no peers.
That is not treated as proof the core is absent.

The Rust trust store in this first increment is an in-memory reference
implementation. It does not persist pairing approvals or implement a pairing
user interface. Persistent trusted-device records must be stored by the existing
secure settings/identity layer and must support explicit revocation and key
rotation with an authenticated approval event.

## Android NSD client (first discovery-only integration)

AutoMindAI Android now starts a bounded 15-second NsdManager scan at application
startup. It resolves the shared DNS-SD service record, validates the stable device
ID, gateway role, protocol, private IPv4 address, WSS path, TLS certificate
fingerprint format and capability list, then reports the candidate to the runtime.
The scan does not create or replace a stored route, send the bearer token, or open
a connection. A discovered device must still be paired and its certificate
fingerprint must be enrolled in trusted settings before a future automatic route
can be enabled. Conflicting announcements for one device ID are rejected.

The Android app currently targets API 36. Android 14+ uses the modern
registerServiceInfoCallback/getHostAddresses path; older versions retain the
resolveService/getHost compatibility fallback. Android's local-network permission
requirement starts for apps targeting API 37; recheck current platform guidance and
add the required permission flow before raising targetSdk to 37.

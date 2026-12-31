use mdns_sd::{ServiceDaemon, ServiceEvent};
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::sync::mpsc::{self, Receiver, RecvTimeoutError};
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant};
use thiserror::Error;

pub const SERVICE_TYPE: &str = "_automindai._tcp.local.";
pub const DISCOVERY_PROTOCOL_VERSION: u32 = 1;
pub const DEVICE_GATEWAY_PATH: &str = "/v1/device-gateway/ws";
const MAX_DEVICE_ID_BYTES: usize = 64;
const MAX_CAPABILITIES: usize = 16;
const MAX_CAPABILITY_BYTES: usize = 32;

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum AgentRole {
    Core,
    Developer,
    Trading,
    Assistant,
    Worker,
    Android,
    Gateway,
}

impl AgentRole {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Core => "core",
            Self::Developer => "developer",
            Self::Trading => "trading",
            Self::Assistant => "assistant",
            Self::Worker => "worker",
            Self::Android => "android",
            Self::Gateway => "gateway",
        }
    }

    fn parse(value: &str) -> Option<Self> {
        match value {
            "core" => Some(Self::Core),
            "developer" => Some(Self::Developer),
            "trading" => Some(Self::Trading),
            "assistant" => Some(Self::Assistant),
            "worker" => Some(Self::Worker),
            "android" => Some(Self::Android),
            "gateway" => Some(Self::Gateway),
            _ => None,
        }
    }
}

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct AgentAdvertisement {
    pub device_id: String,
    pub role: AgentRole,
    pub protocol_version: u32,
    pub capabilities: Vec<String>,
    /// SHA-256 fingerprint of the TLS certificate; public metadata, not a secret.
    pub tls_sha256: String,
    pub endpoint_path: String,
}

impl AgentAdvertisement {
    pub fn validate(&self) -> Result<(), DiscoveryError> {
        if !valid_identifier(&self.device_id, MAX_DEVICE_ID_BYTES) {
            return Err(DiscoveryError::InvalidRecord("invalid device_id".into()));
        }
        if self.protocol_version != DISCOVERY_PROTOCOL_VERSION {
            return Err(DiscoveryError::InvalidRecord(
                "unsupported discovery protocol version".into(),
            ));
        }
        if !valid_fingerprint(&self.tls_sha256) {
            return Err(DiscoveryError::InvalidRecord(
                "TLS certificate fingerprint must be 64 hexadecimal characters".into(),
            ));
        }
        if self.endpoint_path != DEVICE_GATEWAY_PATH {
            return Err(DiscoveryError::InvalidRecord(
                "unexpected Device Gateway endpoint path".into(),
            ));
        }
        validate_capabilities(&self.capabilities)?;
        Ok(())
    }

    fn from_txt(
        device_id: Option<&str>,
        role: Option<&str>,
        protocol: Option<&str>,
        capabilities: Option<&str>,
        tls_sha256: Option<&str>,
        endpoint_path: Option<&str>,
    ) -> Result<Self, DiscoveryError> {
        let role = role
            .and_then(AgentRole::parse)
            .ok_or_else(|| DiscoveryError::InvalidRecord("unknown agent role".into()))?;
        let protocol_version = protocol
            .and_then(|value| value.parse::<u32>().ok())
            .ok_or_else(|| DiscoveryError::InvalidRecord("missing protocol version".into()))?;
        let capability_text = capabilities.unwrap_or_default();
        let mut capabilities = if capability_text.is_empty() {
            Vec::new()
        } else {
            capability_text
                .split(',')
                .map(str::to_owned)
                .collect::<Vec<_>>()
        };
        capabilities.sort();
        let advertisement = Self {
            device_id: device_id.unwrap_or_default().to_owned(),
            role,
            protocol_version,
            capabilities,
            tls_sha256: tls_sha256.unwrap_or_default().to_ascii_lowercase(),
            endpoint_path: endpoint_path.unwrap_or_default().to_owned(),
        };
        advertisement.validate()?;
        Ok(advertisement)
    }
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub struct DiscoveredPeer {
    pub advertisement: AgentAdvertisement,
    pub host: String,
    pub port: u16,
    pub addresses: Vec<String>,
    pub service_name: String,
    /// True when different service records claimed the same stable device ID.
    pub identity_conflict: bool,
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub struct NodeAdvertisement {
    pub device_id: String,
    pub role: AgentRole,
    /// Must be the port of an already running TLS listener.
    pub tls_port: u16,
    pub tls_sha256: String,
    pub capabilities: Vec<String>,
    pub endpoint_path: String,
}

impl NodeAdvertisement {
    pub fn validate(&self) -> Result<(), DiscoveryError> {
        if !valid_identifier(&self.device_id, MAX_DEVICE_ID_BYTES) {
            return Err(DiscoveryError::InvalidRecord("invalid device_id".into()));
        }
        if self.tls_port == 0 {
            return Err(DiscoveryError::InvalidRecord(
                "cannot advertise a service without a listening TLS port".into(),
            ));
        }
        if !valid_fingerprint(&self.tls_sha256) {
            return Err(DiscoveryError::InvalidRecord(
                "TLS certificate fingerprint must be 64 hexadecimal characters".into(),
            ));
        }
        if self.endpoint_path != DEVICE_GATEWAY_PATH {
            return Err(DiscoveryError::InvalidRecord(
                "unexpected Device Gateway endpoint path".into(),
            ));
        }
        validate_capabilities(&self.capabilities)
    }
}

#[derive(Debug, Error)]
pub enum DiscoveryError {
    #[error("mDNS operation failed: {0}")]
    Mdns(String),
    #[error("discovery worker failed: {0}")]
    Worker(String),
    #[error("invalid service advertisement: {0}")]
    InvalidRecord(String),
}

pub struct LocalAgentNetwork {
    daemon: ServiceDaemon,
    events: Receiver<DiscoveredPeer>,
    worker: Option<JoinHandle<()>>,
}

impl LocalAgentNetwork {
    /// Start a bounded local-network browser. This client never connects to
    /// discovered peers; transport authentication is a separate integration.
    pub fn start() -> Result<Self, DiscoveryError> {
        let daemon =
            ServiceDaemon::new().map_err(|error| DiscoveryError::Mdns(error.to_string()))?;
        let browse_events = match daemon.browse(SERVICE_TYPE) {
            Ok(receiver) => receiver,
            Err(error) => {
                let _ = daemon.shutdown();
                return Err(DiscoveryError::Mdns(error.to_string()));
            }
        };

        // A bounded queue prevents repeated multicast announcements from
        // growing memory without limit while the caller is busy.
        let (sender, events) = mpsc::sync_channel(64);
        let worker = thread::Builder::new()
            .name("automindai-mdns-events".into())
            .spawn(move || {
                while let Ok(event) = browse_events.recv() {
                    if let ServiceEvent::ServiceResolved(service) = event {
                        if let Some(peer) = parse_resolved_service(&service) {
                            // Discovery is advisory; drop excess duplicate events
                            // rather than blocking the mDNS event loop.
                            let _ = sender.try_send(peer);
                        }
                    }
                }
            })
            .map_err(|error| {
                let _ = daemon.shutdown();
                DiscoveryError::Worker(error.to_string())
            })?;

        Ok(Self {
            daemon,
            events,
            worker: Some(worker),
        })
    }

    /// Collect all resolved peers seen during the bounded time window.
    /// Results are deduplicated by device ID; discovery never authorizes or connects.
    pub fn discover_for(&self, timeout: Duration) -> Vec<DiscoveredPeer> {
        let bounded_timeout = timeout.min(Duration::from_secs(30));
        let deadline = Instant::now() + bounded_timeout;
        let mut peers: BTreeMap<String, DiscoveredPeer> = BTreeMap::new();
        loop {
            let remaining = deadline.saturating_duration_since(Instant::now());
            if remaining.is_zero() {
                break;
            }
            match self.events.recv_timeout(remaining) {
                Ok(peer) => {
                    let id = peer.advertisement.device_id.clone();
                    match peers.get_mut(&id) {
                        Some(existing) => {
                            if existing.advertisement != peer.advertisement
                                || existing.host != peer.host
                                || existing.port != peer.port
                            {
                                existing.identity_conflict = true;
                            }
                        }
                        None => {
                            peers.insert(id, peer);
                        }
                    }
                }
                Err(RecvTimeoutError::Timeout | RecvTimeoutError::Disconnected) => break,
            }
        }
        peers.into_values().collect()
    }
}

impl Drop for LocalAgentNetwork {
    fn drop(&mut self) {
        let _ = self.daemon.shutdown();
        if let Some(worker) = self.worker.take() {
            let _ = worker.join();
        }
    }
}

fn parse_resolved_service(service: &mdns_sd::ResolvedService) -> Option<DiscoveredPeer> {
    if !service.is_valid() || service.get_primary_type() != SERVICE_TYPE {
        return None;
    }
    let advertisement = AgentAdvertisement::from_txt(
        service.get_property_val_str("device_id"),
        service.get_property_val_str("role"),
        service.get_property_val_str("protocol"),
        service.get_property_val_str("capabilities"),
        service.get_property_val_str("tls_sha256"),
        service.get_property_val_str("endpoint_path"),
    )
    .ok()?;
    if service.get_property_val_str("transport") != Some("tls-v1") {
        return None;
    }
    if service.get_port() == 0
        || service.get_hostname().is_empty()
        || service.get_addresses().is_empty()
    {
        return None;
    }
    let mut addresses = service
        .get_addresses()
        .iter()
        .map(ToString::to_string)
        .collect::<Vec<_>>();
    addresses.sort();
    Some(DiscoveredPeer {
        advertisement,
        host: service.get_hostname().to_owned(),
        port: service.get_port(),
        addresses,
        service_name: service.get_fullname().to_owned(),
        identity_conflict: false,
    })
}

fn valid_identifier(value: &str, max_bytes: usize) -> bool {
    !value.is_empty()
        && value.len() <= max_bytes
        && value.as_bytes()[0].is_ascii_alphanumeric()
        && value
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'-' | b'_' | b'.'))
}

fn valid_fingerprint(value: &str) -> bool {
    value.len() == 64 && value.bytes().all(|byte| byte.is_ascii_hexdigit())
}

fn validate_capabilities(capabilities: &[String]) -> Result<(), DiscoveryError> {
    if capabilities.len() > MAX_CAPABILITIES {
        return Err(DiscoveryError::InvalidRecord(
            "too many advertised capabilities".into(),
        ));
    }
    let total_bytes =
        capabilities.iter().map(String::len).sum::<usize>() + capabilities.len().saturating_sub(1);
    if total_bytes > 180 {
        return Err(DiscoveryError::InvalidRecord(
            "advertised capabilities exceed the TXT record budget".into(),
        ));
    }
    for (index, capability) in capabilities.iter().enumerate() {
        if capability.is_empty()
            || capability.len() > MAX_CAPABILITY_BYTES
            || !capability
                .bytes()
                .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'.' | b'_' | b'-'))
            || capabilities[..index].contains(capability)
        {
            return Err(DiscoveryError::InvalidRecord(
                "capability is duplicated or contains invalid characters/length".into(),
            ));
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn fingerprint() -> String {
        "a".repeat(64)
    }

    #[test]
    fn validates_a_well_formed_agent_announcement() {
        let announcement = AgentAdvertisement {
            device_id: "desktop-core-01".into(),
            role: AgentRole::Core,
            protocol_version: 1,
            capabilities: vec!["chat.exchange".into(), "memory.read".into()],
            tls_sha256: fingerprint(),
            endpoint_path: DEVICE_GATEWAY_PATH.into(),
        };
        assert!(announcement.validate().is_ok());
    }

    #[test]
    fn rejects_invalid_identity_protocol_and_fingerprint() {
        let base = AgentAdvertisement {
            device_id: "../core".into(),
            role: AgentRole::Core,
            protocol_version: 1,
            capabilities: vec![],
            tls_sha256: fingerprint(),
            endpoint_path: DEVICE_GATEWAY_PATH.into(),
        };
        assert!(base.validate().is_err());

        let mut leading_punctuation = base.clone();
        leading_punctuation.device_id = ".core".into();
        assert!(leading_punctuation.validate().is_err());

        let mut unsupported = base.clone();
        unsupported.device_id = "core-1".into();
        unsupported.protocol_version = 2;
        assert!(unsupported.validate().is_err());

        let mut invalid_fingerprint = unsupported;
        invalid_fingerprint.protocol_version = 1;
        invalid_fingerprint.tls_sha256 = "not-a-fingerprint".into();
        assert!(invalid_fingerprint.validate().is_err());
    }

    #[test]
    fn parses_only_known_roles_and_safe_capabilities() {
        let parsed = AgentAdvertisement::from_txt(
            Some("core-1"),
            Some("core"),
            Some("1"),
            Some("chat.exchange,memory.read"),
            Some(&fingerprint()),
            Some(DEVICE_GATEWAY_PATH),
        );
        assert!(parsed.is_ok());

        let unknown_role = AgentAdvertisement::from_txt(
            Some("core-1"),
            Some("root"),
            Some("1"),
            Some("shell.exec"),
            Some(&fingerprint()),
            Some(DEVICE_GATEWAY_PATH),
        );
        assert!(unknown_role.is_err());

        let invalid_capability = AgentAdvertisement::from_txt(
            Some("core-1"),
            Some("core"),
            Some("1"),
            Some("../shell"),
            Some(&fingerprint()),
            Some(DEVICE_GATEWAY_PATH),
        );
        assert!(invalid_capability.is_err());

        let invalid_path = AgentAdvertisement::from_txt(
            Some("core-1"),
            Some("core"),
            Some("1"),
            Some("chat.exchange"),
            Some(&fingerprint()),
            Some("/admin"),
        );
        assert!(invalid_path.is_err());

        let duplicate_capability = AgentAdvertisement::from_txt(
            Some("core-1"),
            Some("core"),
            Some("1"),
            Some("chat.exchange,chat.exchange"),
            Some(&fingerprint()),
            Some(DEVICE_GATEWAY_PATH),
        );
        assert!(duplicate_capability.is_err());

        let empty_capability_slot = AgentAdvertisement::from_txt(
            Some("core-1"),
            Some("core"),
            Some("1"),
            Some("chat.exchange,,memory.read"),
            Some(&fingerprint()),
            Some(DEVICE_GATEWAY_PATH),
        );
        assert!(empty_capability_slot.is_err());
    }

    #[test]
    fn builds_a_well_formed_record_for_a_future_tls_listener_adapter() {
        let config = NodeAdvertisement {
            device_id: "core-1".into(),
            role: AgentRole::Core,
            tls_port: 7443,
            tls_sha256: fingerprint(),
            capabilities: vec!["chat.exchange".into()],
            endpoint_path: DEVICE_GATEWAY_PATH.into(),
        };
        assert!(config.validate().is_ok());
    }

    #[test]
    fn does_not_allow_advertising_without_a_tls_endpoint() {
        let config = NodeAdvertisement {
            device_id: "core-1".into(),
            role: AgentRole::Core,
            tls_port: 0,
            tls_sha256: fingerprint(),
            capabilities: vec!["chat.exchange".into()],
            endpoint_path: DEVICE_GATEWAY_PATH.into(),
        };
        assert!(config.validate().is_err());
    }
}

//! Shared networking and trust primitives for AutoMindAI agents.
//!
//! Discovery is deliberately separate from authorization: a discovered peer
//! remains untrusted until its stable identity and TLS certificate fingerprint
//! match an explicitly provisioned trust record.

pub mod discovery;
pub mod trust;

pub use discovery::{
    AgentAdvertisement, AgentRole, DEVICE_GATEWAY_PATH, DiscoveredPeer, LocalAgentNetwork,
    NodeAdvertisement, SERVICE_TYPE,
};
pub use trust::{TrustDecision, TrustedPeer, TrustedPeerStore};

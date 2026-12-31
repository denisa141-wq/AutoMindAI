use crate::discovery::{AgentAdvertisement, DISCOVERY_PROTOCOL_VERSION};
use serde::{Deserialize, Serialize};
use std::collections::{BTreeMap, BTreeSet};

#[derive(Clone, Debug, Eq, PartialEq, Serialize, Deserialize)]
pub struct TrustedPeer {
    pub device_id: String,
    pub tls_sha256: String,
    pub protocol_version: u32,
    pub allowed_capabilities: BTreeSet<String>,
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub enum TrustDecision {
    Trusted,
    PairingRequired,
    Rejected(&'static str),
}

#[derive(Clone, Debug, Default, Eq, PartialEq, Serialize, Deserialize)]
pub struct TrustedPeerStore {
    peers: BTreeMap<String, TrustedPeer>,
}

impl TrustedPeerStore {
    pub fn insert(&mut self, peer: TrustedPeer) -> Result<(), &'static str> {
        if peer.device_id.is_empty()
            || peer.device_id.len() > 64
            || !peer.device_id.as_bytes()[0].is_ascii_alphanumeric()
            || !peer
                .device_id
                .bytes()
                .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'-' | b'_' | b'.'))
        {
            return Err("invalid device identity");
        }
        if peer.tls_sha256.len() != 64
            || !peer.tls_sha256.bytes().all(|byte| byte.is_ascii_hexdigit())
        {
            return Err("invalid TLS fingerprint");
        }
        if peer.protocol_version != DISCOVERY_PROTOCOL_VERSION {
            return Err("unsupported protocol version");
        }
        if peer.allowed_capabilities.len() > 16 {
            return Err("too many allowed capabilities");
        }
        let allowed_bytes = peer
            .allowed_capabilities
            .iter()
            .map(String::len)
            .sum::<usize>();
        if allowed_bytes > 180 {
            return Err("allowed capabilities exceed the metadata budget");
        }
        if peer.allowed_capabilities.iter().any(|value| {
            value.is_empty()
                || value.len() > 32
                || !value
                    .bytes()
                    .all(|byte| byte.is_ascii_alphanumeric() || matches!(byte, b'.' | b'_' | b'-'))
        }) {
            return Err("invalid capability entry");
        }
        if self.peers.contains_key(&peer.device_id) {
            return Err(
                "peer already exists; identity replacement requires an explicit rotation workflow",
            );
        }
        self.peers.insert(peer.device_id.clone(), peer);
        Ok(())
    }

    pub fn revoke(&mut self, device_id: &str) -> bool {
        self.peers.remove(device_id).is_some()
    }

    pub fn evaluate(&self, candidate: &AgentAdvertisement) -> TrustDecision {
        if candidate.validate().is_err() {
            return TrustDecision::Rejected("invalid discovery metadata");
        }
        let Some(trusted) = self.peers.get(&candidate.device_id) else {
            return TrustDecision::PairingRequired;
        };
        if trusted.protocol_version != candidate.protocol_version {
            return TrustDecision::Rejected("protocol version mismatch");
        }
        if !trusted
            .tls_sha256
            .eq_ignore_ascii_case(&candidate.tls_sha256)
        {
            return TrustDecision::Rejected("TLS fingerprint changed");
        }
        TrustDecision::Trusted
    }

    pub fn allows(&self, candidate: &AgentAdvertisement, capability: &str) -> bool {
        if self.evaluate(candidate) != TrustDecision::Trusted
            || !candidate
                .capabilities
                .iter()
                .any(|value| value == capability)
        {
            return false;
        }
        self.peers
            .get(&candidate.device_id)
            .is_some_and(|peer| peer.allowed_capabilities.contains(capability))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::discovery::AgentRole;

    fn candidate() -> AgentAdvertisement {
        AgentAdvertisement {
            device_id: "main-core".into(),
            role: AgentRole::Core,
            protocol_version: 1,
            capabilities: vec!["chat.exchange".into(), "memory.read".into()],
            tls_sha256: "b".repeat(64),
            endpoint_path: crate::discovery::DEVICE_GATEWAY_PATH.into(),
        }
    }

    #[test]
    fn unknown_peer_requires_pairing() {
        assert_eq!(
            TrustedPeerStore::default().evaluate(&candidate()),
            TrustDecision::PairingRequired
        );
    }

    #[test]
    fn exact_identity_and_fingerprint_are_required() {
        let mut store = TrustedPeerStore::default();
        store
            .insert(TrustedPeer {
                device_id: "main-core".into(),
                tls_sha256: "b".repeat(64),
                protocol_version: 1,
                allowed_capabilities: BTreeSet::from(["chat.exchange".into()]),
            })
            .unwrap();
        assert_eq!(store.evaluate(&candidate()), TrustDecision::Trusted);

        let mut changed = candidate();
        changed.tls_sha256 = "c".repeat(64);
        assert_eq!(
            store.evaluate(&changed),
            TrustDecision::Rejected("TLS fingerprint changed")
        );
    }

    #[test]
    fn does_not_silently_replace_a_trusted_fingerprint() {
        let mut store = TrustedPeerStore::default();
        let original = TrustedPeer {
            device_id: "main-core".into(),
            tls_sha256: "b".repeat(64),
            protocol_version: 1,
            allowed_capabilities: BTreeSet::from(["chat.exchange".into()]),
        };
        store.insert(original.clone()).unwrap();
        let mut replacement = original;
        replacement.tls_sha256 = "c".repeat(64);
        assert!(store.insert(replacement).is_err());
        assert_eq!(store.evaluate(&candidate()), TrustDecision::Trusted);
        assert!(store.revoke("main-core"));
        assert_eq!(store.evaluate(&candidate()), TrustDecision::PairingRequired);
    }

    #[test]
    fn trusted_identity_does_not_grant_unlisted_capabilities() {
        let mut store = TrustedPeerStore::default();
        store
            .insert(TrustedPeer {
                device_id: "main-core".into(),
                tls_sha256: "b".repeat(64),
                protocol_version: 1,
                allowed_capabilities: BTreeSet::from(["chat.exchange".into()]),
            })
            .unwrap();
        let peer = candidate();
        assert!(store.allows(&peer, "chat.exchange"));
        assert!(!store.allows(&peer, "shell.exec"));
    }
}

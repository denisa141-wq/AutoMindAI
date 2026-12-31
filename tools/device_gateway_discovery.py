"""Opt-in DNS-SD/mDNS advertisement for the existing authenticated Device Gateway.

The gateway is advertised only when it has a non-loopback TLS listener and a
readable certificate. Discovery is metadata only; pairing and authorization stay
inside device_gateway.py.
"""
from __future__ import annotations

import hashlib
import ipaddress
import os
import socket
import ssl
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Callable

SERVICE_TYPE = "_automindai._tcp.local."
PROTOCOL_VERSION = 1
ENDPOINT_PATH = "/v1/device-gateway/ws"
ROLE = "gateway"
CAPABILITIES = (
    "agent.collaboration",
    "avatar.present",
    "chat.exchange",
    "device.presence",
    "memory.read",
    "memory.write",
    "model.infer",
    "trading.paper",
)


class DiscoveryConfigurationError(ValueError):
    """The gateway cannot safely publish its local service record."""


def _is_private_advertise_address(value: str) -> bool:
    try:
        address = ipaddress.ip_address(value)
    except ValueError:
        return False
    return (
        address.version == 4
        and address.is_private
        and not address.is_loopback
        and not address.is_link_local
        and not address.is_multicast
        and not address.is_unspecified
    )


def parse_advertised_addresses(value: str) -> tuple[str, ...]:
    addresses = tuple(sorted(set(item.strip() for item in value.split(",") if item.strip())))
    if not addresses:
        raise DiscoveryConfigurationError(
            "set AUTOMINDAI_DEVICE_GATEWAY_MDNS_ADDRESSES to private LAN IPv4 addresses"
        )
    if any(not _is_private_advertise_address(item) for item in addresses):
        raise DiscoveryConfigurationError(
            "mDNS can advertise private, non-loopback IPv4 addresses only"
        )
    return addresses


def certificate_sha256(certificate_path: str | os.PathLike[str]) -> str:
    try:
        pem = Path(certificate_path).read_text(encoding="ascii")
        der = ssl.PEM_cert_to_DER_cert(pem)
    except (OSError, UnicodeError, ValueError) as exc:
        raise DiscoveryConfigurationError("TLS certificate cannot be read or parsed") from exc
    if not isinstance(der, bytes) or not der:
        raise DiscoveryConfigurationError("TLS certificate has no DER data")
    return hashlib.sha256(der).hexdigest()


@dataclass(frozen=True)
class GatewayServiceRecord:
    device_id: str
    addresses: tuple[str, ...]
    port: int
    tls_sha256: str
    capabilities: tuple[str, ...] = CAPABILITIES
    role: str = ROLE
    protocol: int = PROTOCOL_VERSION
    endpoint_path: str = ENDPOINT_PATH

    def validate(self) -> None:
        if (
            not self.device_id
            or len(self.device_id) > 64
            or not self.device_id[0].isascii()
            or not self.device_id[0].isalnum()
            or any(not (char.isascii() and (char.isalnum() or char in "._-")) for char in self.device_id)
        ):
            raise DiscoveryConfigurationError("invalid gateway device identity")
        if not 1 <= self.port <= 65535:
            raise DiscoveryConfigurationError("invalid TLS listener port")
        if self.protocol != PROTOCOL_VERSION or self.role != ROLE:
            raise DiscoveryConfigurationError("unsupported discovery role or protocol")
        if self.endpoint_path != ENDPOINT_PATH:
            raise DiscoveryConfigurationError("unexpected Device Gateway endpoint path")
        if len(self.tls_sha256) != 64 or any(
            char not in "0123456789abcdef" for char in self.tls_sha256
        ):
            raise DiscoveryConfigurationError("invalid TLS certificate fingerprint")
        if not self.addresses or any(not _is_private_advertise_address(item) for item in self.addresses):
            raise DiscoveryConfigurationError("gateway must advertise private LAN addresses only")
        if (
            len(self.capabilities) > 16
            or len(",".join(self.capabilities)) > 180
            or len(set(self.capabilities)) != len(self.capabilities)
            or any(
                not value
                or len(value) > 32
                or any(not (char.isascii() and (char.isalnum() or char in "._-")) for char in value)
                for value in self.capabilities
            )
        ):
            raise DiscoveryConfigurationError("gateway capability record exceeds TXT bounds")


class DeviceGatewayAdvertiser:
    """Register/unregister the existing WSS gateway with DNS-SD.

    Factories are injectable so unit tests can verify lifecycle without sending
    multicast packets or depending on a live network interface.
    """

    def __init__(
        self,
        record: GatewayServiceRecord,
        zeroconf_factory: Callable[..., Any] | None = None,
        service_info_factory: Callable[..., Any] | None = None,
    ):
        record.validate()
        self._record = record
        self._zeroconf_factory = zeroconf_factory
        self._service_info_factory = service_info_factory
        self._zeroconf: Any | None = None
        self._service_info: Any | None = None

    @classmethod
    def from_environment(
        cls,
        node_id: str,
        bind_host: str,
        port: int,
        certificate_path: str,
    ) -> "DeviceGatewayAdvertiser":
        bind_value = bind_host.strip().lower()
        if bind_value == "0.0.0.0":
            pass
        else:
            try:
                bind_address = ipaddress.ip_address(bind_value)
            except ValueError as exc:
                raise DiscoveryConfigurationError(
                    "gateway bind host must be 0.0.0.0 or a private LAN IPv4 address"
                ) from exc
            if (
                not isinstance(bind_address, ipaddress.IPv4Address)
                or not bind_address.is_private
                or bind_address.is_loopback
                or bind_address.is_link_local
                or bind_address.is_multicast
                or bind_address.is_unspecified
            ):
                raise DiscoveryConfigurationError(
                    "refusing to advertise a loopback, public, or non-IPv4 gateway bind"
                )
        addresses = parse_advertised_addresses(
            os.environ.get("AUTOMINDAI_DEVICE_GATEWAY_MDNS_ADDRESSES", "")
        )
        record = GatewayServiceRecord(
            device_id=node_id,
            addresses=addresses,
            port=port,
            tls_sha256=certificate_sha256(certificate_path),
        )
        return cls(record)

    @property
    def record(self) -> GatewayServiceRecord:
        return self._record

    def start(self) -> None:
        if self._zeroconf is not None:
            return
        if self._zeroconf_factory is None or self._service_info_factory is None:
            try:
                from zeroconf import ServiceInfo, Zeroconf
            except ImportError as exc:
                raise RuntimeError(
                    "mDNS is enabled but zeroconf is not installed; "
                    "install tools/device_gateway_requirements.txt"
                ) from exc
            zeroconf_factory = Zeroconf
            service_info_factory = ServiceInfo
        else:
            zeroconf_factory = self._zeroconf_factory
            service_info_factory = self._service_info_factory

        safe_id = self._record.device_id.replace(".", "-")
        server = f"automindai-{safe_id}.local."
        instance = f"AutoMindAI Gateway {safe_id}.{SERVICE_TYPE}"
        properties = {
            "device_id": self._record.device_id,
            "role": self._record.role,
            "protocol": str(self._record.protocol),
            "capabilities": ",".join(self._record.capabilities),
            "transport": "tls-v1",
            "tls_sha256": self._record.tls_sha256,
            "endpoint_path": self._record.endpoint_path,
        }
        service_info = service_info_factory(
            type_=SERVICE_TYPE,
            name=instance,
            addresses=[socket.inet_aton(address) for address in self._record.addresses],
            port=self._record.port,
            properties=properties,
            server=server,
        )
        zeroconf = zeroconf_factory(interfaces=list(self._record.addresses))
        try:
            zeroconf.register_service(service_info)
        except Exception:
            zeroconf.close()
            raise
        self._service_info = service_info
        self._zeroconf = zeroconf

    def close(self) -> None:
        zeroconf, service_info = self._zeroconf, self._service_info
        self._zeroconf = None
        self._service_info = None
        if zeroconf is None:
            return
        try:
            if service_info is not None:
                zeroconf.unregister_service(service_info)
        finally:
            zeroconf.close()

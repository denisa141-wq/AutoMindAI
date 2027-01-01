from __future__ import annotations

from dataclasses import dataclass
import os
from urllib.parse import urlsplit


@dataclass(frozen=True)
class Settings:
    token: str
    upstream_base_url: str
    upstream_api_key: str
    upstream_model: str
    timeout_seconds: float = 60.0
    max_response_bytes: int = 2 * 1024 * 1024
    max_tokens: int = 4096
    allow_insecure_loopback_upstream: bool = False

    @classmethod
    def from_env(cls) -> "Settings":
        return cls(
            token=os.getenv("AUTOMINDAI_CHAT_TOKEN", "").strip(),
            upstream_base_url=os.getenv("AUTOMINDAI_CHAT_UPSTREAM_URL", "").strip().rstrip("/"),
            upstream_api_key=os.getenv("AUTOMINDAI_CHAT_UPSTREAM_KEY", "").strip(),
            upstream_model=os.getenv("AUTOMINDAI_CHAT_UPSTREAM_MODEL", "").strip(),
            timeout_seconds=float(os.getenv("AUTOMINDAI_CHAT_TIMEOUT_SECONDS", "60")),
            max_response_bytes=int(os.getenv("AUTOMINDAI_CHAT_MAX_RESPONSE_BYTES", str(2 * 1024 * 1024))),
            max_tokens=int(os.getenv("AUTOMINDAI_CHAT_MAX_TOKENS", "4096")),
            allow_insecure_loopback_upstream=os.getenv(
                "AUTOMINDAI_CHAT_ALLOW_INSECURE_LOOPBACK_UPSTREAM", "false"
            ).strip().lower() in {"1", "true", "yes"},
        )

    def configuration_error(self) -> str | None:
        if len(self.token) < 32:
            return "AUTOMINDAI_CHAT_TOKEN must contain at least 32 characters"
        if not self.upstream_api_key:
            return "AUTOMINDAI_CHAT_UPSTREAM_KEY is not configured"
        if not self.upstream_model:
            return "AUTOMINDAI_CHAT_UPSTREAM_MODEL is not configured"
        if not self.upstream_base_url:
            return "AUTOMINDAI_CHAT_UPSTREAM_URL is not configured"
        if not 0 < self.timeout_seconds <= 300:
            return "AUTOMINDAI_CHAT_TIMEOUT_SECONDS must be between 0 and 300"
        if not 1024 <= self.max_response_bytes <= 16 * 1024 * 1024:
            return "AUTOMINDAI_CHAT_MAX_RESPONSE_BYTES must be between 1024 and 16777216"
        if not 1 <= self.max_tokens <= 4096:
            return "AUTOMINDAI_CHAT_MAX_TOKENS must be between 1 and 4096"
        try:
            parsed = urlsplit(self.upstream_base_url)
            host = parsed.hostname or ""
            port = parsed.port
        except ValueError:
            return "AUTOMINDAI_CHAT_UPSTREAM_URL is invalid"
        if parsed.username is not None or parsed.password is not None or parsed.query or parsed.fragment:
            return "AUTOMINDAI_CHAT_UPSTREAM_URL contains forbidden URL components"
        if parsed.scheme == "https" and host:
            return None
        if (
            self.allow_insecure_loopback_upstream
            and parsed.scheme == "http"
            and host in {"127.0.0.1", "::1", "localhost"}
            and port is not None
        ):
            return None
        return "Upstream must use HTTPS (or explicitly enabled HTTP loopback for development)"

from __future__ import annotations

import pytest

from tools.evolution.model_request import build_approval_request


class CurrentManager:
    def approval_request(self, version: str, action: str = "activate") -> bytes:
        return f"current:{action}:{version}".encode()


class LegacyVersionManager:
    def approval_message(self, version: str) -> bytes:
        return f"legacy-activate:{version}".encode()


class LegacyNoArgManager:
    def approval_message(self) -> bytes:
        return b"legacy-activation-only"


class LegacyRequestManager:
    def approval_request(self, version: str) -> bytes:
        return f"legacy-request:{version}".encode()


def test_current_manager_binds_activate_and_rollback_actions():
    manager = CurrentManager()
    assert build_approval_request(manager, "v20261225_091500_abcdef12", "activate") == b"current:activate:v20261225_091500_abcdef12"
    assert build_approval_request(manager, "v20261225_091500_abcdef12", "rollback") == b"current:rollback:v20261225_091500_abcdef12"


def test_legacy_approval_message_fallback_is_activation_only():
    assert build_approval_request(LegacyVersionManager(), "v20261225_091500_abcdef12") == b"legacy-activate:v20261225_091500_abcdef12"
    assert build_approval_request(LegacyNoArgManager(), "v20261225_091500_abcdef12") == b"legacy-activation-only"
    with pytest.raises(ValueError, match="lacks an action-specific"):
        build_approval_request(LegacyVersionManager(), "v20261225_091500_abcdef12", "rollback")


def test_legacy_single_argument_approval_request_is_activation_only():
    assert build_approval_request(LegacyRequestManager(), "v20261225_091500_abcdef12") == b"legacy-request:v20261225_091500_abcdef12"
    with pytest.raises(ValueError, match="activation only"):
        build_approval_request(LegacyRequestManager(), "v20261225_091500_abcdef12", "rollback")


def test_unknown_or_malformed_manager_fails_closed():
    class Empty:
        pass

    class Invalid:
        def approval_request(self, version: str, action: str = "activate"):
            return "not-bytes"

    with pytest.raises(ValueError):
        build_approval_request(Empty(), "v20261225_091500_abcdef12")
    with pytest.raises(ValueError, match="invalid approval payload"):
        build_approval_request(Invalid(), "v20261225_091500_abcdef12")


def test_model_request_rejects_noncanonical_version_and_unhashable_action():
    with pytest.raises(ValueError, match="canonical registry"):
        build_approval_request(CurrentManager(), "../active.json")
    with pytest.raises(ValueError, match="action"):
        build_approval_request(CurrentManager(), "v20261225_091500_abcdef12", [])

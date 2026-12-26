from __future__ import annotations

import os
import stat
from pathlib import Path

import pytest

from tools.evolution.runtime_gate import (
    RuntimeGateUnavailable,
    assert_idle,
    publish_status,
    wait_until_idle,
)


@pytest.fixture(autouse=True)
def _private_test_umask():
    previous_umask = os.umask(0o077)
    try:
        yield
    finally:
        os.umask(previous_umask)


def test_missing_stale_and_symlinked_heartbeats_fail_closed(tmp_path):
    state = tmp_path / "state"
    state.mkdir(mode=0o700)
    with pytest.raises(RuntimeGateUnavailable):
        assert_idle(state)

    publish_status(state, app_active=True, user_interacting=False,
                   diagnostics_active=False, resource_pressure="none", background_allowed=True, observed_at=100)
    with pytest.raises(RuntimeGateUnavailable, match="stale"):
        assert_idle(state, now=200)

    status = state / "runtime-status.json"
    status.unlink()
    outside = tmp_path / "outside.json"
    outside.write_text("{}", encoding="utf-8")
    status.symlink_to(outside)
    with pytest.raises(RuntimeGateUnavailable):
        assert_idle(state)


def test_only_fresh_fully_idle_low_pressure_state_is_allowed(tmp_path):
    state = tmp_path / "state"
    publish_status(state, app_active=True, user_interacting=False,
                   diagnostics_active=False, resource_pressure="none", background_allowed=True, observed_at=100)
    assert_idle(state, now=110)

    cases = [
        ({"user_interacting": True}, "interaction"),
        ({"diagnostics_active": True}, "diagnostics"),
        ({"resource_pressure": "moderate"}, "pressure"),
        ({"app_active": False}, "not reporting"),
        ({"resource_pressure": "unknown"}, "pressure"),
    ]
    for overrides, message in cases:
        values = {
            "app_active": True,
            "user_interacting": False,
            "diagnostics_active": False,
            "resource_pressure": "none",
            "background_allowed": True,
            "observed_at": 100,
        }
        values.update(overrides)
        publish_status(state, **values)
        with pytest.raises(RuntimeGateUnavailable, match=message):
            assert_idle(state, now=110)


def test_publish_enforces_private_permissions_under_group_umask(tmp_path):
    state = tmp_path / "private-state"
    previous_umask = os.umask(0o002)
    try:
        publish_status(
            state,
            app_active=True,
            user_interacting=False,
            diagnostics_active=False,
            resource_pressure="none",
            background_allowed=True,
        )
    finally:
        os.umask(previous_umask)

    assert stat.S_IMODE(state.stat().st_mode) == 0o700
    assert stat.S_IMODE((state / "runtime-status.json").stat().st_mode) == 0o600
    assert_idle(state)


def test_publish_rejects_invalid_values_and_symlink_state(tmp_path):
    state = tmp_path / "state"
    with pytest.raises(ValueError):
        publish_status(state, app_active=1, user_interacting=False,
                       diagnostics_active=False, resource_pressure="none")
    with pytest.raises(ValueError):
        publish_status(state, app_active=True, user_interacting=False,
                       diagnostics_active=False, resource_pressure="low")

    outside = tmp_path / "outside"
    outside.mkdir()
    link = tmp_path / "state-link"
    link.symlink_to(outside, target_is_directory=True)
    with pytest.raises(ValueError, match="symlink"):
        publish_status(link, app_active=True, user_interacting=False,
                       diagnostics_active=False, resource_pressure="none")


def test_non_finite_timestamps_and_symlink_state_directories_fail_closed(tmp_path):
    state = tmp_path / "state"
    publish_status(state, app_active=True, user_interacting=False,
                   diagnostics_active=False, resource_pressure="none")
    status = state / "runtime-status.json"
    payload = status.read_text(encoding="utf-8").replace('"observed_at":', '"observed_at":NaN, "ignored":')
    status.write_text(payload, encoding="utf-8")
    with pytest.raises(RuntimeGateUnavailable, match="cannot be read safely"):
        assert_idle(state)

    outside = tmp_path / "outside"
    outside.mkdir()
    link = tmp_path / "state-link"
    link.symlink_to(outside, target_is_directory=True)
    with pytest.raises(RuntimeGateUnavailable, match="symlink"):
        assert_idle(link)
    with pytest.raises(ValueError, match="finite"):
        publish_status(state, app_active=True, user_interacting=False,
                       diagnostics_active=False, resource_pressure="none", observed_at=float("nan"))

@pytest.mark.parametrize("timestamp", [float("nan"), float("inf"), float("-inf"), 10 ** 400])
def test_publish_rejects_non_finite_timestamps(tmp_path, timestamp):
    with pytest.raises(ValueError, match="finite"):
        publish_status(tmp_path / "state", app_active=True, user_interacting=False,
                       diagnostics_active=False, resource_pressure="none",
                       observed_at=timestamp)


@pytest.mark.parametrize("timestamp", ["NaN", "Infinity", "-Infinity"])
def test_read_rejects_non_finite_json_timestamps(tmp_path, timestamp):
    state = tmp_path / "state"
    state.mkdir(mode=0o700)
    status = state / "runtime-status.json"
    status.write_text(
        '{"schema_version":2,"observed_at":' + timestamp +
        ',"app_active":true,"user_interacting":false,'
        '"diagnostics_active":false,"resource_pressure":"none","background_allowed":true}',
        encoding="utf-8",
    )
    with pytest.raises(RuntimeGateUnavailable, match="cannot be read safely"):
        assert_idle(state, now=110)


@pytest.mark.parametrize("schema_version", [True, 1.0, "1"])
def test_read_rejects_non_integer_schema_versions(tmp_path, schema_version):
    state = tmp_path / "state"
    state.mkdir(mode=0o700)
    status = state / "runtime-status.json"
    import json
    status.write_text(json.dumps({
        "schema_version": schema_version,
        "observed_at": 100,
        "app_active": True,
        "user_interacting": False,
        "diagnostics_active": False,
        "resource_pressure": "none",
    }), encoding="utf-8")
    with pytest.raises(RuntimeGateUnavailable, match="schema"):
        assert_idle(state, now=110)


def test_read_rejects_duplicate_heartbeat_keys(tmp_path):
    state = tmp_path / "state"
    state.mkdir(mode=0o700)
    status = state / "runtime-status.json"
    status.write_text(
        '{"schema_version":2,"observed_at":100,"app_active":true,'
        '"user_interacting":false,"diagnostics_active":false,'
        '"resource_pressure":"none","background_allowed":false,'
        '"background_allowed":true}',
        encoding="utf-8",
    )
    with pytest.raises(RuntimeGateUnavailable, match="cannot be read safely"):
        assert_idle(state, now=110)


def test_read_rejects_unrepresentably_large_integer_timestamp(tmp_path):
    state = tmp_path / "state"
    state.mkdir(mode=0o700)
    status = state / "runtime-status.json"
    status.write_text(
        '{"schema_version":2,"observed_at":' + str(10 ** 400) +
        ',"app_active":true,"user_interacting":false,'
        '"diagnostics_active":false,"resource_pressure":"none","background_allowed":true}',
        encoding="utf-8",
    )
    with pytest.raises(RuntimeGateUnavailable, match="timestamp"):
        assert_idle(state, now=110)


def test_resource_profile_must_explicitly_allow_background_work(tmp_path):
    state = tmp_path / "state"
    publish_status(state, app_active=True, user_interacting=False,
                   diagnostics_active=False, resource_pressure="none",
                   background_allowed=False, observed_at=100)
    with pytest.raises(RuntimeGateUnavailable, match="resource profile"):
        assert_idle(state, now=110)


def test_read_rejects_symlinked_state_directory_and_oversized_file(tmp_path):
    real_state = tmp_path / "real-state"
    publish_status(real_state, app_active=True, user_interacting=False,
                   diagnostics_active=False, resource_pressure="none", observed_at=100)
    link = tmp_path / "state-link"
    link.symlink_to(real_state, target_is_directory=True)
    with pytest.raises(RuntimeGateUnavailable, match="symlink"):
        assert_idle(link, now=110)

    status = real_state / "runtime-status.json"
    status.write_text(" " * 4097, encoding="utf-8")
    with pytest.raises(RuntimeGateUnavailable, match="size limit"):
        assert_idle(real_state, now=110)


def test_desktop_runtime_gate_tracks_pointer_touch_and_persistent_cpu_samples():
    root = Path(__file__).resolve().parents[1]
    source = (root / "src/gui/chat_controller.cpp").read_text(encoding="utf-8")
    header = (root / "src/gui/chat_controller.hpp").read_text(encoding="utf-8")

    for event in ("MouseMove", "HoverMove", "TouchUpdate", "TabletMove"):
        assert f"case QEvent::{event}:" in source
    assert "if (wasIdle) publishRuntimeHeartbeat(false, false);" in source
    assert "if (state == Qt::ApplicationActive)" in source
    assert "PlatformHardwareMonitor hardwareMonitor_;" in header
    assert "collect_hardware_snapshot()" not in source
    assert source.count("hardwareMonitor_.sample()") >= 3


@pytest.mark.parametrize("interval", [0, -1, float("nan"), float("inf"), float("-inf"), True])
def test_wait_until_idle_rejects_invalid_polling_intervals(tmp_path, interval):
    with pytest.raises(ValueError, match="finite positive"):
        wait_until_idle(tmp_path / "state", stop_check=lambda _: None,
                        sleep_seconds=interval)


def test_read_rejects_symlinked_parent_component(tmp_path):
    real_parent = tmp_path / "real-parent"
    state = real_parent / "state"
    publish_status(state, app_active=True, user_interacting=False,
                   diagnostics_active=False, resource_pressure="none",
                   background_allowed=True, observed_at=100)
    linked_parent = tmp_path / "linked-parent"
    linked_parent.symlink_to(real_parent, target_is_directory=True)
    with pytest.raises(RuntimeGateUnavailable):
        assert_idle(linked_parent / "state", now=110)


def test_unsupported_platform_file_open_fails_closed(tmp_path, monkeypatch):
    state = tmp_path / "state"
    publish_status(state, app_active=True, user_interacting=False,
                   diagnostics_active=False, resource_pressure="none",
                   background_allowed=True, observed_at=100)
    import os
    monkeypatch.setattr(os, "supports_dir_fd", set())
    with pytest.raises(RuntimeGateUnavailable, match="descriptor-relative"):
        assert_idle(state, now=110)


def test_read_fails_closed_without_no_follow_flag(tmp_path, monkeypatch):
    state = tmp_path / "state"
    publish_status(
        state,
        app_active=True,
        user_interacting=False,
        diagnostics_active=False,
        resource_pressure="none",
        background_allowed=True,
        observed_at=100,
    )
    # Simulate an OS that does not expose the no-follow open primitive.
    monkeypatch.setattr("tools.evolution.runtime_gate._O_NOFOLLOW", None)
    with pytest.raises(RuntimeGateUnavailable, match="descriptor-relative"):
        assert_idle(state, now=110)


@pytest.mark.parametrize("target,mode", [("directory", 0o777), ("file", 0o666)])
def test_read_rejects_runtime_state_writable_by_other_users(tmp_path, target, mode):
    import os
    if not hasattr(os, "geteuid"):
        pytest.skip("POSIX ownership checks are unavailable")

    state = tmp_path / "state"
    publish_status(
        state,
        app_active=True,
        user_interacting=False,
        diagnostics_active=False,
        resource_pressure="none",
        background_allowed=True,
        observed_at=100,
    )
    (state if target == "directory" else state / "runtime-status.json").chmod(mode)
    with pytest.raises(RuntimeGateUnavailable, match="writable by another user"):
        assert_idle(state, now=110)

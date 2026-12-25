from __future__ import annotations

import time
from pathlib import Path

import pytest

from tools.evolution.daemon import EvolutionDaemon
from tools.evolution.runtime_gate import publish_status


def _publish(state: Path, *, interacting: bool = False, allowed: bool = True):
    publish_status(
        state,
        app_active=True,
        user_interacting=interacting,
        diagnostics_active=False,
        resource_pressure="none",
        background_allowed=allowed,
        observed_at=time.time(),
    )


def test_daemon_runs_only_after_fresh_idle_heartbeat_and_honors_max_steps(tmp_path):
    state = tmp_path / "state"
    _publish(state)
    stop = {"value": False}
    observed = []

    def runner(status, should_continue):
        assert status["background_allowed"] is True
        assert should_continue()
        observed.append("step")
        stop["value"] = True
        return True

    daemon = EvolutionDaemon(state, runner, lambda: stop["value"])
    assert daemon.run(max_steps=1) == 1
    assert observed == ["step"]


def test_daemon_does_not_run_while_user_is_interacting(tmp_path):
    state = tmp_path / "state"
    _publish(state, interacting=True)
    stop = {"value": False}
    calls = []

    def runner(_status, _should_continue):
        calls.append("unexpected")
        return True

    # Stop on the first heartbeat wait: no step may be dispatched while busy.
    checks = {"count": 0}

    def stop_requested():
        checks["count"] += 1
        return checks["count"] >= 2

    daemon = EvolutionDaemon(
        state, runner, stop_requested, poll_seconds=0.01, idle_poll_seconds=0.01
    )
    assert daemon.run() == 0
    assert calls == []


def test_daemon_step_receives_live_pause_probe(tmp_path):
    state = tmp_path / "state"
    _publish(state)
    stop = {"value": False}
    probe_values = []

    def runner(_status, should_continue):
        probe_values.append(should_continue())
        _publish(state, interacting=True)
        probe_values.append(should_continue())
        stop["value"] = True
        return False

    daemon = EvolutionDaemon(state, runner, lambda: stop["value"])
    assert daemon.run() == 0
    assert probe_values == [True, False]


@pytest.mark.parametrize("interval", [0, -1, float("nan"), float("inf"), True])
def test_daemon_rejects_invalid_poll_intervals(tmp_path, interval):
    with pytest.raises(ValueError, match="finite and positive"):
        EvolutionDaemon(tmp_path, lambda *_: False, lambda: True, poll_seconds=interval)


def test_daemon_rejects_invalid_max_steps(tmp_path):
    _publish(tmp_path)
    daemon = EvolutionDaemon(tmp_path, lambda *_: False, lambda: True)
    with pytest.raises(ValueError, match="positive integer"):
        daemon.run(max_steps=0)



def test_daemon_resumes_when_heartbeat_returns_idle(monkeypatch, tmp_path):
    import tools.evolution.runtime_gate as runtime_gate

    state = tmp_path / "state"
    _publish(state, interacting=True)
    stop = {"value": False}
    released = {"value": False}
    original_sleep = runtime_gate.time.sleep

    def release_idle(_seconds):
        if not released["value"]:
            _publish(state, interacting=False)
            released["value"] = True
        original_sleep(0.001)

    monkeypatch.setattr(runtime_gate.time, "sleep", release_idle)
    calls = []

    def runner(_status, should_continue):
        assert should_continue()
        calls.append("resumed")
        stop["value"] = True
        return True

    daemon = EvolutionDaemon(
        state, runner, lambda: stop["value"],
        poll_seconds=0.01, idle_poll_seconds=0.01
    )
    assert daemon.run(max_steps=1) == 1
    assert released["value"] is True
    assert calls == ["resumed"]

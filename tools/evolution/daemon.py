"""Cooperative Self-Evolution daemon loop gated by the desktop runtime heartbeat."""
from __future__ import annotations

import math
import time
from pathlib import Path
from typing import Callable

from tools.evolution.runtime_gate import (
    RuntimeGateUnavailable,
    assert_idle,
    wait_until_idle,
)


class DaemonStopRequested(Exception):
    """Raised by the stop probe to interrupt a heartbeat wait immediately."""


class EvolutionDaemon:
    """Run one trusted step at a time; pause between steps when the app is busy.

    The step runner must poll the supplied should_continue callback at safe
    points and persist its checkpoint before returning when it becomes false.
    This class never launches commands or loads downloaded handlers.
    """

    def __init__(
        self,
        state: Path,
        step_runner: Callable[[dict, Callable[[], bool]], bool],
        stop_requested: Callable[[], bool],
        *,
        poll_seconds: float = 1.0,
        idle_poll_seconds: float = 5.0,
        log: Callable[[str], None] | None = None,
    ) -> None:
        if not callable(step_runner) or not callable(stop_requested):
            raise ValueError("trusted step_runner and stop_requested callbacks are required")
        if not self._valid_interval(poll_seconds) or not self._valid_interval(idle_poll_seconds):
            raise ValueError("daemon polling intervals must be finite and positive")
        self.state = Path(state)
        self.step_runner = step_runner
        self.stop_requested = stop_requested
        self.poll_seconds = poll_seconds
        self.idle_poll_seconds = idle_poll_seconds
        self.log = log

    @staticmethod
    def _valid_interval(value: float) -> bool:
        return (
            not isinstance(value, bool)
            and isinstance(value, (int, float))
            and math.isfinite(value)
            and value > 0
        )

    def _wait(self, seconds: float) -> None:
        remaining = seconds
        while remaining > 0 and not self.stop_requested():
            interval = min(0.25, remaining)
            time.sleep(interval)
            remaining -= interval

    def run(self, *, max_steps: int | None = None) -> int:
        if max_steps is not None and (
            isinstance(max_steps, bool) or not isinstance(max_steps, int) or max_steps < 1
        ):
            raise ValueError("max_steps must be a positive integer when supplied")
        completed_steps = 0
        while not self.stop_requested():
            try:
                status = wait_until_idle(
                    self.state,
                    stop_check=lambda _state: (
                        (_ for _ in ()).throw(DaemonStopRequested())
                        if self.stop_requested() else None
                    ),
                    sleep_seconds=self.poll_seconds,
                    log=self.log,
                )
            except DaemonStopRequested:
                break
            if self.stop_requested():
                break

            def should_continue() -> bool:
                if self.stop_requested():
                    return False
                try:
                    assert_idle(self.state)
                    return True
                except RuntimeGateUnavailable:
                    return False

            try:
                did_work = bool(self.step_runner(status, should_continue))
            except RuntimeGateUnavailable as error:
                if self.log:
                    self.log(f"evolution step paused: {error}")
                did_work = False
            if did_work:
                completed_steps += 1
                if max_steps is not None and completed_steps >= max_steps:
                    break
            else:
                self._wait(self.idle_poll_seconds)
        return completed_steps

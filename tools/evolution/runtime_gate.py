"""Fail-closed gate for background work based on a fresh app runtime heartbeat."""
from __future__ import annotations

import json
import math
import os
import stat
import time
import uuid
from pathlib import Path

STATUS_NAME = "runtime-status.json"
MAX_STATUS_BYTES = 4096
DEFAULT_MAX_AGE_SECONDS = 15
ALLOWED_PRESSURE = {"none"}
VALID_PRESSURE = {"none", "moderate", "severe", "critical", "unknown"}


class RuntimeGateUnavailable(RuntimeError):
    """Background work must pause until the app reports a safe idle state."""


def _safe_state_directory(state: Path) -> Path:
    """Return a normalized directory path after rejecting symlink components."""
    path = Path(os.path.abspath(os.fspath(state)))
    for component in (path, *path.parents):
        try:
            if component.is_symlink():
                raise RuntimeGateUnavailable("runtime state path contains a symlink")
        except OSError as error:
            raise RuntimeGateUnavailable(f"runtime state path cannot be inspected: {error}") from error
    if not path.is_dir():
        raise RuntimeGateUnavailable("runtime state directory is missing or unsafe")
    try:
        resolved = path.resolve(strict=True)
    except OSError as error:
        raise RuntimeGateUnavailable(f"runtime state directory cannot be resolved: {error}") from error
    if os.path.normcase(os.fspath(resolved)) != os.path.normcase(os.fspath(path)):
        raise RuntimeGateUnavailable("runtime state path resolves through a symlink")
    return path


def _open_state_directory(state: Path) -> int:
    """Open every directory component without following symlinks.

    The returned descriptor pins the verified directory. Callers must open
    children relative to it and close it after use. Platforms lacking the
    required descriptor-relative primitives fail closed.
    """
    absolute = Path(os.path.abspath(os.fspath(state)))
    if (os.open not in os.supports_dir_fd or
            not hasattr(os, "O_DIRECTORY") or
            not hasattr(os, "O_NOFOLLOW")):
        # Windows does not expose dir_fd/O_NOFOLLOW through os.open. Retain
        # the conservative path validation there; POSIX uses pinned handles.
        checked = _safe_state_directory(absolute)
        try:
            return os.open(checked, os.O_RDONLY | getattr(os, "O_CLOEXEC", 0))
        except OSError as error:
            raise RuntimeGateUnavailable(
                f"runtime state directory cannot be opened safely: {error}"
            ) from error

    directory_flags = (
        os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW |
        getattr(os, "O_CLOEXEC", 0)
    )
    descriptor = None
    try:
        descriptor = os.open(absolute.anchor or os.sep, directory_flags)
        for component in absolute.parts[1:]:
            next_descriptor = os.open(
                component, directory_flags, dir_fd=descriptor
            )
            opened = os.fstat(next_descriptor)
            if not stat.S_ISDIR(opened.st_mode):
                os.close(next_descriptor)
                raise RuntimeGateUnavailable(
                    "runtime state path contains a non-directory component"
                )
            os.close(descriptor)
            descriptor = next_descriptor
        return descriptor
    except RuntimeGateUnavailable:
        if descriptor is not None:
            os.close(descriptor)
        raise
    except OSError as error:
        if descriptor is not None:
            os.close(descriptor)
        raise RuntimeGateUnavailable(
            f"runtime state directory cannot be opened safely: {error}"
        ) from error


def _reject_json_constant(value: str):
    raise ValueError(f"non-standard JSON constant: {value}")


def _reject_duplicate_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate JSON key: {key}")
        result[key] = value
    return result


def _is_finite_number(value: object) -> bool:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return False
    try:
        return math.isfinite(value)
    except (OverflowError, TypeError, ValueError):
        return False


def read_status(state: Path, *, now: float | None = None,
                max_age_seconds: int = DEFAULT_MAX_AGE_SECONDS) -> dict:
    if not _is_finite_number(max_age_seconds) or max_age_seconds < 0:
        raise RuntimeGateUnavailable("runtime heartbeat age limit is invalid")
    current = time.time() if now is None else now
    if not _is_finite_number(current):
        raise RuntimeGateUnavailable("current time for runtime heartbeat validation is invalid")

    descriptor_relative_open = (
        os.open in os.supports_dir_fd and
        hasattr(os, "O_DIRECTORY") and hasattr(os, "O_NOFOLLOW")
    )
    directory_descriptor = (
        _open_state_directory(Path(state)) if descriptor_relative_open else None
    )
    file_descriptor = None
    flags = (
        os.O_RDONLY | os.O_NOFOLLOW |
        getattr(os, "O_CLOEXEC", 0) | getattr(os, "O_NONBLOCK", 0)
    )
    try:
        # Resolve the heartbeat relative to the already-pinned directory. This
        # closes the directory-component swap race in pathname-based checks.
        if descriptor_relative_open:
            file_descriptor = os.open(
                STATUS_NAME, flags, dir_fd=directory_descriptor
            )
        else:
            # Fallback for platforms without descriptor-relative open. Compare
            # the opened inode with a fresh lstat to detect ordinary path swaps.
            directory = _safe_state_directory(Path(state))
            status_path = directory / STATUS_NAME
            file_descriptor = os.open(status_path, flags & ~getattr(os, "O_NOFOLLOW", 0))
        opened = os.fstat(file_descriptor)
        if not stat.S_ISREG(opened.st_mode):
            raise RuntimeGateUnavailable("runtime heartbeat is not a regular file")
        if opened.st_size > MAX_STATUS_BYTES:
            raise RuntimeGateUnavailable("runtime heartbeat exceeds the size limit")
        if not descriptor_relative_open:
            link_info = status_path.lstat()
            if stat.S_ISLNK(link_info.st_mode) or (
                link_info.st_dev, link_info.st_ino
            ) != (opened.st_dev, opened.st_ino):
                raise RuntimeGateUnavailable(
                    "runtime heartbeat changed during secure open"
                )
        with os.fdopen(file_descriptor, "rb", closefd=False) as stream:
            raw = stream.read(MAX_STATUS_BYTES + 1)
        if len(raw) > MAX_STATUS_BYTES:
            raise RuntimeGateUnavailable("runtime heartbeat exceeds the size limit")
        payload = json.loads(
            raw.decode("utf-8"),
            parse_constant=_reject_json_constant,
            object_pairs_hook=_reject_duplicate_keys,
        )
    except RuntimeGateUnavailable:
        raise
    except (OSError, UnicodeError, json.JSONDecodeError, ValueError) as error:
        raise RuntimeGateUnavailable(
            f"runtime heartbeat cannot be read safely: {error}"
        ) from error
    finally:
        if file_descriptor is not None:
            os.close(file_descriptor)
        if directory_descriptor is not None:
            os.close(directory_descriptor)

    schema_version = payload.get("schema_version") if isinstance(payload, dict) else None
    if (not isinstance(payload, dict) or isinstance(schema_version, bool) or
            not isinstance(schema_version, int) or schema_version != 2):
        raise RuntimeGateUnavailable("runtime heartbeat schema is invalid")
    observed_at = payload.get("observed_at")
    if not _is_finite_number(observed_at):
        raise RuntimeGateUnavailable("runtime heartbeat timestamp is invalid")
    age = current - observed_at
    if age < -5 or age > max_age_seconds:
        raise RuntimeGateUnavailable("runtime heartbeat is stale or from the future")
    required_booleans = ("app_active", "user_interacting", "diagnostics_active", "background_allowed")
    if any(type(payload.get(key)) is not bool for key in required_booleans):
        raise RuntimeGateUnavailable("runtime heartbeat activity flags are invalid")
    pressure = payload.get("resource_pressure")
    if not isinstance(pressure, str) or pressure not in VALID_PRESSURE:
        raise RuntimeGateUnavailable("runtime pressure value is invalid")
    return payload


def assert_idle(state: Path, *, now: float | None = None,
                max_age_seconds: int = DEFAULT_MAX_AGE_SECONDS) -> dict:
    payload = read_status(state, now=now, max_age_seconds=max_age_seconds)
    if not payload["app_active"]:
        raise RuntimeGateUnavailable("AutoMindAI is not reporting an active runtime")
    if payload["user_interacting"]:
        raise RuntimeGateUnavailable("user interaction has priority")
    if payload["diagnostics_active"]:
        raise RuntimeGateUnavailable("vehicle diagnostics have priority")
    if not payload["background_allowed"]:
        raise RuntimeGateUnavailable("runtime resource profile does not permit background work")
    if payload["resource_pressure"] not in ALLOWED_PRESSURE:
        raise RuntimeGateUnavailable("resource pressure is not clear")
    return payload


def publish_status(state: Path, *, app_active: bool, user_interacting: bool,
                   diagnostics_active: bool, resource_pressure: str,
                   background_allowed: bool = False,
                   observed_at: float | None = None) -> Path:
    """Atomically publish one heartbeat; caller must refresh it periodically."""
    if any(type(value) is not bool for value in
           (app_active, user_interacting, diagnostics_active, background_allowed)):
        raise ValueError("activity and background permission flags must be booleans")
    if not isinstance(resource_pressure, str) or resource_pressure not in VALID_PRESSURE:
        raise ValueError("invalid resource pressure")
    timestamp = time.time() if observed_at is None else observed_at
    if not _is_finite_number(timestamp):
        raise ValueError("observed_at must be a finite number")

    state = Path(os.path.abspath(os.fspath(state)))
    for component in (state, *state.parents):
        if component.is_symlink():
            raise ValueError("runtime state path must not contain symlinks")
    state.mkdir(parents=True, exist_ok=True)
    for component in (state, *state.parents):
        if component.is_symlink():
            raise ValueError("runtime state path must not contain symlinks")
    path = state / STATUS_NAME
    if path.is_symlink():
        raise ValueError("runtime heartbeat must not be a symlink")
    data = {
        "schema_version": 2,
        "observed_at": timestamp,
        "app_active": app_active,
        "user_interacting": user_interacting,
        "diagnostics_active": diagnostics_active,
        "resource_pressure": resource_pressure,
        "background_allowed": background_allowed,
    }
    temporary = path.with_name(f".{path.name}.{os.getpid()}.{uuid.uuid4().hex}.tmp")
    try:
        with open(temporary, "x", encoding="utf-8") as stream:
            json.dump(data, stream, sort_keys=True, separators=(",", ":"), allow_nan=False)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)
    return path


def wait_until_idle(state: Path, *, stop_check, sleep_seconds: float = 5.0,
                    log=None) -> dict:
    """Wait without consuming work resources; STOP remains immediately actionable."""
    if not _is_finite_number(sleep_seconds) or sleep_seconds <= 0.0:
        raise ValueError("sleep_seconds must be a finite positive number")
    last_reason = None
    while True:
        stop_check(state)
        try:
            return assert_idle(state)
        except RuntimeGateUnavailable as error:
            reason = str(error)
            if reason != last_reason and log:
                log(f"background work paused: {reason}")
                last_reason = reason
            remaining = max(0.0, sleep_seconds)
            while remaining > 0.0:
                stop_check(state)
                step = min(0.25, remaining)
                time.sleep(step)
                remaining -= step

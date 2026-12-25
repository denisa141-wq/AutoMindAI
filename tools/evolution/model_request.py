"""Offline owner approval request adapter for current and legacy checkpoint managers."""
from __future__ import annotations

import argparse
import base64
import inspect
import json
import re
from pathlib import Path
from typing import Any

_VERSION = re.compile(r"^v\d{8}_\d{6}_[a-f0-9]{8}$")


def _parameters(method: Any) -> dict[str, inspect.Parameter]:
    try:
        return dict(inspect.signature(method).parameters)
    except (TypeError, ValueError) as error:
        raise ValueError("checkpoint manager approval API cannot be inspected safely") from error


def build_approval_request(manager: Any, version: str, action: str = "activate") -> bytes:
    """Prefer the current action-specific API; legacy compatibility is activation-only."""
    if not isinstance(action, str) or action not in {"activate", "rollback"}:
        raise ValueError("unsupported checkpoint approval action")
    if not isinstance(version, str) or not _VERSION.fullmatch(version):
        raise ValueError("checkpoint version must use the canonical registry format")

    current = getattr(manager, "approval_request", None)
    if callable(current):
        parameters = _parameters(current)
        if "action" in parameters:
            result = current(version, action=action)
        elif len(parameters) >= 2:
            result = current(version, action)
        elif len(parameters) == 1 and action == "activate":
            result = current(version)
        else:
            raise ValueError("legacy approval_request supports activation only")
        if not isinstance(result, bytes) or not result:
            raise ValueError("checkpoint manager returned an invalid approval payload")
        return result

    # Older archived managers exposed approval_message; never use that API
    # for rollback because it cannot bind a rollback-specific action.
    legacy = getattr(manager, "approval_message", None)
    if not callable(legacy) or action != "activate":
        raise ValueError("checkpoint manager lacks an action-specific approval API")
    parameters = _parameters(legacy)
    if len(parameters) == 0:
        result = legacy()
    elif len(parameters) == 1:
        result = legacy(version)
    else:
        raise ValueError("legacy approval_message signature is unsupported")
    if not isinstance(result, bytes) or not result:
        raise ValueError("legacy checkpoint manager returned an invalid approval payload")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--registry", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--action", choices=("activate", "rollback"), default="activate")
    args = parser.parse_args()
    from training_engine.registry.checkpoint_manager import CheckpointManager
    manager = CheckpointManager(args.registry)
    payload = build_approval_request(manager, args.version, args.action)
    print(json.dumps({
        "version": args.version,
        "action": args.action,
        "encoding": "base64",
        "payload": base64.b64encode(payload).decode("ascii"),
    }, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

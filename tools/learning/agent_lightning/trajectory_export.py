#!/usr/bin/env python3
"""Validate and export approved AutoMindAI experience records for offline training.

This tool is deliberately offline: it never contacts a trainer or uploads data.
Synthetic records are accepted by default. Creator-approved records require an
explicit CLI flag and an approval ID on every record.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import re
import sys
import tempfile
from datetime import datetime
from pathlib import Path
from typing import Any

SCHEMA_VERSION = 1
MAX_INPUT_BYTES = 64 * 1024 * 1024
MAX_RECORDS = 100_000
MAX_TEXT_CHARS = 16_384
MAX_CHECKS = 64
TASK_TYPES = {
    "conversation",
    "avatar_expression",
    "voice_turn",
    "diagnostics_simulation",
    "code_task",
}
ALLOWED_FIELDS = {
    "schema_version",
    "episode_id",
    "task_type",
    "input",
    "output",
    "reward",
    "checks",
    "classification",
    "approval_id",
    "created_at_utc",
    "model_id",
    "policy_version",
}
SECRET_PATTERNS = (
    re.compile(r"(?i)\b(api[_-]?key|access[_-]?token|refresh[_-]?token|password|passwd|secret)\s*[:=]\s*[^\s,;]+"),
    re.compile(r"-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----"),
    re.compile(r"\b[A-HJ-NPR-Z0-9]{17}\b"),  # VIN-like identifier
    re.compile(r"(?<!\d)(?:\+?\d[\s().-]*){9,15}(?!\d)"),  # phone-like sequence
    re.compile(r"(?i)\b[A-Z0-9._%+-]+@[A-Z0-9.-]+\.[A-Z]{2,}\b"),
)


class TrajectoryError(ValueError):
    pass


def _text(value: Any, field: str, *, required: bool = True, limit: int = 512) -> str:
    if not isinstance(value, str):
        raise TrajectoryError(f"{field} must be a string")
    if required and not value.strip():
        raise TrajectoryError(f"{field} must not be empty")
    if len(value) > limit:
        raise TrajectoryError(f"{field} exceeds {limit} characters")
    return value


def _scan_sensitive(text: str, field: str) -> None:
    for pattern in SECRET_PATTERNS:
        if pattern.search(text):
            raise TrajectoryError(f"{field} contains a secret or personal identifier pattern")


def _reject_duplicate_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    """Reject ambiguous JSON objects instead of silently accepting the last key."""
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise TrajectoryError(f"duplicate JSON key: {key}")
        result[key] = value
    return result


def validate_record(record: Any, *, allow_creator_approved: bool = False) -> dict[str, Any]:
    if not isinstance(record, dict):
        raise TrajectoryError("record must be a JSON object")
    unknown = set(record) - ALLOWED_FIELDS
    if unknown:
        raise TrajectoryError(f"unsupported fields: {', '.join(sorted(unknown))}")
    required = {
        "schema_version", "episode_id", "task_type", "input", "output",
        "reward", "checks", "classification", "created_at_utc",
    }
    missing = required - set(record)
    if missing:
        raise TrajectoryError(f"missing fields: {', '.join(sorted(missing))}")
    if type(record["schema_version"]) is not int or record["schema_version"] != SCHEMA_VERSION:
        raise TrajectoryError("unsupported schema_version")

    episode_id = _text(record["episode_id"], "episode_id", limit=128)
    _scan_sensitive(episode_id, "episode_id")
    task_type = _text(record["task_type"], "task_type", limit=64)
    if task_type not in TASK_TYPES:
        raise TrajectoryError("task_type is not allowlisted")
    input_text = _text(record["input"], "input", limit=MAX_TEXT_CHARS)
    output_text = _text(record["output"], "output", limit=MAX_TEXT_CHARS)
    for field, value in (("input", input_text), ("output", output_text)):
        _scan_sensitive(value, field)

    reward = record["reward"]
    if isinstance(reward, bool) or not isinstance(reward, (int, float)):
        raise TrajectoryError("reward must be a finite number from 0 to 1")
    if not math.isfinite(float(reward)) or not 0.0 <= float(reward) <= 1.0:
        raise TrajectoryError("reward must be a finite number from 0 to 1")

    checks = record["checks"]
    if not isinstance(checks, list) or len(checks) > MAX_CHECKS:
        raise TrajectoryError(f"checks must be a list of at most {MAX_CHECKS} items")
    normalized_checks = []
    for index, check in enumerate(checks):
        if not isinstance(check, dict) or set(check) != {"name", "passed"}:
            raise TrajectoryError(f"checks[{index}] must contain only name and passed")
        name = _text(check["name"], f"checks[{index}].name", limit=128)
        _scan_sensitive(name, f"checks[{index}].name")
        if type(check["passed"]) is not bool:
            raise TrajectoryError(f"checks[{index}].passed must be boolean")
        normalized_checks.append({"name": name, "passed": check["passed"]})

    classification = _text(record["classification"], "classification", limit=32)
    if classification == "synthetic":
        if "approval_id" in record:
            raise TrajectoryError("synthetic records must not carry approval_id")
    elif classification == "creator_approved":
        if not allow_creator_approved:
            raise TrajectoryError("creator-approved data requires --allow-creator-approved")
        approval_id = _text(record.get("approval_id"), "approval_id", limit=128)\n        _scan_sensitive(approval_id, "approval_id")
    else:
        raise TrajectoryError("classification must be synthetic or creator_approved")

    timestamp = _text(record["created_at_utc"], "created_at_utc", limit=40)
    try:
        parsed = datetime.fromisoformat(timestamp.replace("Z", "+00:00"))
    except ValueError as exc:
        raise TrajectoryError("created_at_utc must be an ISO-8601 timestamp") from exc
    if parsed.tzinfo is None or parsed.utcoffset() is None:
        raise TrajectoryError("created_at_utc must include a timezone")

    normalized: dict[str, Any] = {
        "schema_version": SCHEMA_VERSION,
        "episode_id": episode_id,
        "task_type": task_type,
        "input": input_text,
        "output": output_text,
        "reward": float(reward),
        "checks": normalized_checks,
        "classification": classification,
        "created_at_utc": timestamp,
    }
    if classification == "creator_approved":
        normalized["approval_id"] = record["approval_id"]
    for field in ("model_id", "policy_version"):
        if field in record:
            normalized[field] = _text(record[field], field, limit=128)
            _scan_sensitive(normalized[field], field)
    return normalized


def export_jsonl(source: Path, destination: Path, *, allow_creator_approved: bool = False) -> int:
    if source.resolve() == destination.resolve():
        raise TrajectoryError("input and output paths must differ")
    size = source.stat().st_size
    if size > MAX_INPUT_BYTES:
        raise TrajectoryError(f"input exceeds {MAX_INPUT_BYTES} bytes")

    records: list[dict[str, Any]] = []
    with source.open("r", encoding="utf-8") as stream:
        for line_number, line in enumerate(stream, start=1):
            if not line.strip():
                continue
            try:
                parsed = json.loads(line, object_pairs_hook=_reject_duplicate_keys)
                records.append(validate_record(parsed, allow_creator_approved=allow_creator_approved))
            except (json.JSONDecodeError, TrajectoryError) as exc:
                raise TrajectoryError(f"line {line_number}: {exc}") from exc
            if len(records) > MAX_RECORDS:
                raise TrajectoryError(f"input exceeds {MAX_RECORDS} records")
    if not records:
        raise TrajectoryError("input contains no records")

    destination.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary_name = tempfile.mkstemp(prefix=destination.name + ".", suffix=".tmp", dir=destination.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as output:
            for record in records:
                output.write(json.dumps(record, ensure_ascii=False, separators=(",", ":")) + "\n")
            output.flush()
            os.fsync(output.fileno())
        os.replace(temporary_name, destination)
    except Exception:
        try:
            os.unlink(temporary_name)
        except FileNotFoundError:
            pass
        raise
    return len(records)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="source JSONL trajectory file")
    parser.add_argument("output", type=Path, help="validated JSONL output file")
    parser.add_argument("--allow-creator-approved", action="store_true",
                        help="allow records with creator_approved classification and approval_id")
    args = parser.parse_args(argv)
    try:
        count = export_jsonl(args.input, args.output,
                             allow_creator_approved=args.allow_creator_approved)
    except (OSError, UnicodeError, TrajectoryError) as exc:
        print(f"trajectory export rejected: {exc}", file=sys.stderr)
        return 2
    print(f"validated and exported {count} trajectory record(s); no network transfer performed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

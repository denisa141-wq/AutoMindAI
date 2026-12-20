#!/usr/bin/env python3
"""Generate deterministic, synthetic-only Agent Lightning trajectory fixtures.

This tool never reads conversations, memory, diagnostic sessions, vehicle data,
credentials, or external sources. It creates canned fictional examples and
passes them through the existing offline trajectory validator/exporter.
"""
from __future__ import annotations

import argparse
from copy import deepcopy
import json
import sys
import tempfile
from pathlib import Path
from typing import Any

from trajectory_export import TrajectoryError, export_jsonl

CREATED_AT_UTC = "2026-01-01T00:00:00Z"
MAX_SYNTHETIC_RECORDS = 10_000

_TEMPLATES: tuple[dict[str, Any], ...] = (
    {
        "task_type": "conversation",
        "input": "Synthetic prompt: explain a fictional workshop status dashboard.",
        "output": "Synthetic response: the dashboard summarizes simulated subsystem states.",
        "reward": 0.95,
        "checks": [
            {"name": "synthetic_only", "passed": True},
            {"name": "response_present", "passed": True},
        ],
    },
    {
        "task_type": "avatar_expression",
        "input": "Synthetic command: express curiosity during a neutral greeting.",
        "output": "Synthetic avatar state: curiosity=0.7; interest=0.6; fatigue=0.0.",
        "reward": 0.9,
        "checks": [
            {"name": "expression_values_bounded", "passed": True},
            {"name": "synthetic_only", "passed": True},
        ],
    },
    {
        "task_type": "voice_turn",
        "input": "Синтетическая фраза для проверки речевого контура.",
        "output": "Синтетический ответ сформирован без обращения к микрофону или записи пользователя.",
        "reward": 0.9,
        "checks": [
            {"name": "no_microphone_capture", "passed": True},
            {"name": "synthetic_only", "passed": True},
        ],
    },
    {
        "task_type": "diagnostics_simulation",
        "input": "Synthetic bench scenario: simulated sensor channel A reports 2.4 volts.",
        "output": "Synthetic result: value recorded in the fixture; no vehicle or ECU was accessed.",
        "reward": 1.0,
        "checks": [
            {"name": "no_vehicle_connection", "passed": True},
            {"name": "synthetic_only", "passed": True},
        ],
    },
    {
        "task_type": "code_task",
        "input": "Synthetic coding task: verify that a bounded queue rejects an item at capacity.",
        "output": "Synthetic result: the capacity boundary is handled by the test fixture.",
        "reward": 0.95,
        "checks": [
            {"name": "bounded_queue_contract", "passed": True},
            {"name": "synthetic_only", "passed": True},
        ],
    },
)


def build_synthetic_records(count: int, start_index: int = 0) -> list[dict[str, Any]]:
    """Return deterministic fictional records; never accepts caller-provided text."""
    if type(count) is not int or not 1 <= count <= MAX_SYNTHETIC_RECORDS:
        raise TrajectoryError(
            f"count must be an integer from 1 to {MAX_SYNTHETIC_RECORDS}"
        )
    if type(start_index) is not int or start_index < 0 or start_index + count > 2_147_483_647:
        raise TrajectoryError("start_index must be a non-negative bounded integer")

    records: list[dict[str, Any]] = []
    for index in range(start_index, start_index + count):
        template = deepcopy(_TEMPLATES[index % len(_TEMPLATES)])
        episode_id = f"synthetic-factory-v1-{index + 1:06d}"
        fixture_suffix = f" Fixture reference: {episode_id}."
        template["input"] += fixture_suffix
        template["output"] += fixture_suffix
        records.append({
            "schema_version": 1,
            "episode_id": episode_id,
            **template,
            "classification": "synthetic",
            "created_at_utc": CREATED_AT_UTC,
            "model_id": "synthetic-fixture-v1",
            "policy_version": "synthetic-only-v1",
        })
    return records


def write_synthetic_dataset(output: Path, count: int, start_index: int = 0) -> int:
    """Validate and atomically export the canned synthetic dataset as JSONL."""
    output = output.expanduser()
    records = build_synthetic_records(count, start_index)
    output.parent.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory(prefix="automindai-synthetic-trajectories-") as temp_dir:
        source = Path(temp_dir) / "synthetic-input.jsonl"
        with source.open("w", encoding="utf-8", newline="\n") as stream:
            for record in records:
                stream.write(json.dumps(record, ensure_ascii=False, separators=(",", ":")))
                stream.write("\n")
        return export_jsonl(source, output, allow_creator_approved=False)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="destination JSONL file")
    parser.add_argument("--count", type=int, default=len(_TEMPLATES),
                        help=f"number of synthetic records (1..{MAX_SYNTHETIC_RECORDS})")
    parser.add_argument("--start-index", type=int, default=0,
                        help="zero-based fixture range offset; use a disjoint range for holdout data")
    args = parser.parse_args(argv)
    try:
        count = write_synthetic_dataset(args.output, args.count, args.start_index)
    except (OSError, UnicodeError, TrajectoryError) as exc:
        print(f"synthetic trajectory generation rejected: {exc}", file=sys.stderr)
        return 2
    print(f"generated and validated {count} synthetic record(s); no input capture or network transfer")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

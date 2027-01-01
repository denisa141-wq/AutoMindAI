#!/usr/bin/env python3
"""Run each gateway test suite in its own import context.

The services intentionally use the package name `app`; running pytest over
all test trees in one interpreter causes module-name collisions. This runner
isolates them in subprocesses and returns non-zero if any suite fails.
"""
from __future__ import annotations

import subprocess
import sys
from pathlib import Path

SERVER_DIR = Path(__file__).resolve().parent
SUITES = ("speech_gateway", "memory_gateway", "chat_gateway")


def main() -> int:
    failures: list[str] = []
    for suite in SUITES:
        print(f"== {suite} ==", flush=True)
        result = subprocess.run(
            [sys.executable, "-m", "pytest", "-q", "tests"],
            cwd=SERVER_DIR / suite,
            check=False,
        )
        if result.returncode:
            failures.append(suite)
    if failures:
        print("FAILED suites: " + ", ".join(failures), file=sys.stderr)
        return 1
    print("All gateway test suites passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

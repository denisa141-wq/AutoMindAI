#!/usr/bin/env python3
"""Safely add Stage29 Android runtime dependencies to the Qwen3 PR Gradle file."""
from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

EXPECTED_BASE = "d54e8129c12361fee0062f9aac163c4d454cbb0c"
EXPECTED_BRANCH = "docs/android-qwen3-migration-gate"
MARKER = "// AutoMindAI Stage29 integration: WorkManager runtime"
DOCUMENT_FILE_LINE = '    implementation("androidx.documentfile:documentfile:{version}")'
WORK_MANAGER_LINE = '    implementation("androidx.work:work-runtime:2.12.0")'


def transform(content: str) -> str:
    """Return the guarded Gradle update while preserving DocumentFile 1.0.1/1.1.0."""
    version_code_values = ["versionCode = 2", "versionCode = 4"]
    found_code = [value for value in version_code_values if content.count(value) == 1]
    if len(found_code) != 1:
        raise RuntimeError("Expected exactly one supported Android versionCode (2 or 4)")
    content = content.replace(found_code[0], "versionCode = 4", 1)

    version_name_values = ['versionName = "0.2.0"', 'versionName = "0.4.0"']
    found_name = [value for value in version_name_values if content.count(value) == 1]
    if len(found_name) != 1:
        raise RuntimeError("Expected exactly one supported Android versionName (0.2.0 or 0.4.0)")
    content = content.replace(found_name[0], 'versionName = "0.4.0"', 1)

    document_lines = [DOCUMENT_FILE_LINE.format(version=v) for v in ("1.0.1", "1.1.0")]
    found_document = [line for line in document_lines if content.count(line) == 1]
    if len(found_document) != 1:
        raise RuntimeError("Expected exactly one DocumentFile dependency at version 1.0.1 or 1.1.0")

    if content.count(WORK_MANAGER_LINE) > 1:
        raise RuntimeError("Duplicate WorkManager dependency detected")
    if content.count(MARKER) > 1:
        raise RuntimeError("Duplicate Stage29 Gradle marker detected")
    if WORK_MANAGER_LINE not in content:
        anchor = found_document[0] + "\n"
        if content.count(anchor) != 1:
            raise RuntimeError("Could not find a unique DocumentFile dependency insertion point")
        content = content.replace(anchor, anchor + MARKER + "\n" + WORK_MANAGER_LINE + "\n", 1)
    elif MARKER not in content:
        content = content.replace(WORK_MANAGER_LINE, MARKER + "\n" + WORK_MANAGER_LINE, 1)

    # Guard the result instead of silently accepting a different WorkManager version.
    work_dependencies = [line.strip() for line in content.splitlines() if "androidx.work:work-runtime:" in line]
    if work_dependencies != [WORK_MANAGER_LINE.strip()]:
        raise RuntimeError(f"Unexpected WorkManager dependency configuration: {work_dependencies}")
    return content


def run_git(root: Path, *args: str) -> str:
    return subprocess.check_output(["git", "-C", str(root), *args], text=True).strip()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    args = parser.parse_args()
    root = args.repo_root.resolve()
    target = root / "android/app/build.gradle.kts"
    if not target.is_file():
        raise SystemExit(f"build.gradle.kts not found under {root}")
    branch = run_git(root, "branch", "--show-current")
    head = run_git(root, "rev-parse", "HEAD")
    if branch != EXPECTED_BRANCH:
        raise SystemExit(f"Refusing unexpected branch {branch!r}; expected {EXPECTED_BRANCH!r}")
    ancestor = subprocess.run(
        ["git", "-C", str(root), "merge-base", "--is-ancestor", EXPECTED_BASE, head],
        check=False,
    )
    if ancestor.returncode != 0:
        raise SystemExit(f"HEAD {head} is not based on verified PR #513 head {EXPECTED_BASE}")

    original = target.read_text(encoding="utf-8")
    updated = transform(original)
    if updated == original:
        print("Stage29 Gradle integration is already present; no changes made.")
        return 0

    backup_root = root / ".local-backups/stage29-gradle"
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    backup = backup_root / stamp / "build.gradle.kts"
    backup.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(target, backup)
    target.write_text(updated, encoding="utf-8", newline="\n")
    print(f"Updated {target}")
    print(f"Backup: {backup}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"INTEGRATION ABORTED: {exc}", file=sys.stderr)
        raise SystemExit(2)

#!/usr/bin/env python3
"""Regenerate or validate FILE_MANIFEST.txt from tracked source files."""
from __future__ import annotations

import argparse
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "FILE_MANIFEST.txt"
EXCLUDED_TOP_LEVEL = {"legacy", "releases", ".git"}
HEADER = (
    "AutoMindAI current mainline source manifest (maintenance branch snapshot)\n"
    "Historical archives, legacy snapshots, and generated release archives are intentionally excluded.\n"
    "Regenerate with: python tools/update_file_manifest.py\n"
    "Validate with: python tools/update_file_manifest.py --check\n\n"
)


def tracked_paths() -> list[str]:
    """Use the Git index so generated runner files cannot make the manifest drift."""
    try:
        output = subprocess.check_output(
            ["git", "-C", str(ROOT), "ls-files", "-z"],
            stderr=subprocess.DEVNULL,
        )
    except (OSError, subprocess.CalledProcessError):
        # Keep the maintenance command usable in exported source archives.
        return [
            path.relative_to(ROOT).as_posix()
            for path in ROOT.rglob("*")
            if path.is_file()
        ]

    return [
        item.decode("utf-8")
        for item in output.split(b"\0")
        if item
    ]


def expected_content() -> str:
    paths = []
    for name in tracked_paths():
        relative = Path(name)
        if name == "FILE_MANIFEST.txt" or relative.suffix.lower() == ".zip":
            continue
        if relative.parts and relative.parts[0] in EXCLUDED_TOP_LEVEL:
            continue
        paths.append(relative.as_posix())

    # Keep the manifest in the same case-insensitive path order used by the
    # repository inventory, including on case-sensitive Linux runners.
    paths.append("FILE_MANIFEST.txt")
    ordered_paths = sorted(set(paths), key=lambda name: (name.casefold(), name))
    return HEADER + "".join(f"{name}\n" for name in ordered_paths)


def manifest_paths(content: str) -> set[str]:
    """Read only entries after the exact header separator."""
    _header, separator, body = content.partition("\n\n")
    if not separator:
        return set()
    return {line for line in body.splitlines() if line}


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="fail if the manifest is stale")
    args = parser.parse_args()
    expected = expected_content()
    if args.check:
        actual = MANIFEST.read_text(encoding="utf-8") if MANIFEST.exists() else ""
        if actual != expected:
            print("FILE_MANIFEST.txt is stale. Run: python tools/update_file_manifest.py")
            actual_paths = manifest_paths(actual)
            expected_paths = manifest_paths(expected)
            for path in sorted(expected_paths - actual_paths, key=lambda name: (name.casefold(), name)):
                print(f"MISSING: {path}")
            for path in sorted(actual_paths - expected_paths, key=lambda name: (name.casefold(), name)):
                print(f"UNEXPECTED: {path}")
            return 1
        print("FILE_MANIFEST.txt is current.")
        return 0
    MANIFEST.write_text(expected, encoding="utf-8", newline="\n")
    print(f"Updated FILE_MANIFEST.txt with {len(manifest_paths(expected))} paths.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

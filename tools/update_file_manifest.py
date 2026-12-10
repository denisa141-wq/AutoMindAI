#!/usr/bin/env python3
"""Regenerate or validate FILE_MANIFEST.txt from the current source tree."""
from __future__ import annotations
import argparse
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "FILE_MANIFEST.txt"
EXCLUDED_TOP_LEVEL = {"legacy", "releases", ".git"}
HEADER = ("AutoMindAI current mainline source manifest (maintenance branch snapshot)\n"
          "Historical archives, legacy snapshots, and generated release archives are intentionally excluded.\n"
          "Regenerate with: python tools/update_file_manifest.py\n"
          "Validate with: python tools/update_file_manifest.py --check\n\n")
def expected_content() -> str:
    paths = []
    for path in ROOT.rglob("*"):
        if not path.is_file() or path == MANIFEST or path.suffix.lower() == ".zip":
            continue
        relative = path.relative_to(ROOT)
        if relative.parts and relative.parts[0] in EXCLUDED_TOP_LEVEL:
            continue
        paths.append(relative.as_posix())
    paths.append("FILE_MANIFEST.txt")
    return HEADER + "".join(f"{name}\n" for name in sorted(set(paths)))
def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="fail if the manifest is stale")
    args = parser.parse_args()
    expected = expected_content()
    if args.check:
        actual = MANIFEST.read_text(encoding="utf-8") if MANIFEST.exists() else ""
        if actual != expected:
            print("FILE_MANIFEST.txt is stale. Run: python tools/update_file_manifest.py")
            return 1
        print("FILE_MANIFEST.txt is current.")
        return 0
    MANIFEST.write_text(expected, encoding="utf-8", newline="\n")
    print(f"Updated FILE_MANIFEST.txt with {len(expected.splitlines()) - len(HEADER.splitlines())} paths.")
    return 0
if __name__ == "__main__":
    raise SystemExit(main())

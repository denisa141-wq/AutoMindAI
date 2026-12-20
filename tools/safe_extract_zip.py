#!/usr/bin/env python3
"""Extract an untrusted ZIP into a fresh directory without traversal or link attacks."""
from __future__ import annotations
import argparse
import os
import shutil
import stat
import zipfile
from pathlib import Path, PurePosixPath

MAX_ENTRIES = 4096
MAX_FILE_BYTES = 100 * 1024 * 1024
MAX_TOTAL_BYTES = 500 * 1024 * 1024
MAX_RATIO = 200

def safe_extract(archive: Path, destination: Path) -> int:
    destination = destination.resolve()
    if destination.exists() and any(destination.iterdir()):
        raise ValueError("destination must be empty")
    destination.mkdir(parents=True, exist_ok=True)
    total = 0
    seen: set[str] = set()
    with zipfile.ZipFile(archive) as zf:
        infos = zf.infolist()
        if not infos or len(infos) > MAX_ENTRIES:
            raise ValueError("invalid ZIP entry count")
        for info in infos:
            raw = info.filename
            if not raw or "\\" in raw or raw.startswith("/"):
                raise ValueError(f"unsafe ZIP path: {raw!r}")
            rel = PurePosixPath(raw)
            if any(part in ("", ".", "..") for part in rel.parts) or (rel.parts and ":" in rel.parts[0]):
                raise ValueError(f"unsafe ZIP path: {raw!r}")
            normalized = rel.as_posix().rstrip("/")
            if normalized in seen:
                raise ValueError(f"duplicate ZIP path: {normalized}")
            seen.add(normalized)
            mode = (info.external_attr >> 16) & 0xFFFF
            file_type = stat.S_IFMT(mode)
            if file_type == stat.S_IFLNK or file_type not in (0, stat.S_IFREG, stat.S_IFDIR):
                raise ValueError(f"links and special files are forbidden: {raw!r}")
            if info.flag_bits & 0x1:
                raise ValueError("encrypted ZIP entries are forbidden")
            if info.file_size > MAX_FILE_BYTES:
                raise ValueError(f"ZIP member exceeds per-file limit: {raw!r}")
            total += info.file_size
            if total > MAX_TOTAL_BYTES:
                raise ValueError("ZIP exceeds total uncompressed size limit")
            if info.file_size and (info.compress_size == 0 or info.file_size / info.compress_size > MAX_RATIO):
                raise ValueError(f"suspicious compression ratio: {raw!r}")
            target = (destination / Path(*rel.parts)).resolve()
            if target != destination and destination not in target.parents:
                raise ValueError(f"ZIP path escapes destination: {raw!r}")
            if info.is_dir():
                target.mkdir(parents=True, exist_ok=True)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with zf.open(info, "r") as src, target.open("xb") as dst:
                shutil.copyfileobj(src, dst, length=1024 * 1024)
            os.chmod(target, 0o600)
    return len(infos)

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    count = safe_extract(args.archive, args.destination)
    print(f"Safely extracted {count} ZIP entries")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())

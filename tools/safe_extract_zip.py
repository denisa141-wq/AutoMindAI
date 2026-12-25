#!/usr/bin/env python3
"""Fail-closed ZIP/TAR extraction into a fresh, isolated directory."""
from __future__ import annotations

import argparse
import os
import shutil
import stat
import tarfile
import tempfile
import zipfile
from pathlib import Path
from typing import BinaryIO

MAX_ENTRIES = 4096
MAX_FILE_BYTES = 100 * 1024 * 1024
MAX_TOTAL_BYTES = 500 * 1024 * 1024
MAX_RATIO = 200
CHUNK_SIZE = 1024 * 1024


def _safe_member_path(raw: str) -> tuple[str, ...]:
    if not isinstance(raw, str) or not raw or "\x00" in raw or "\\" in raw:
        raise ValueError("archive member path is empty or contains forbidden characters")
    if raw.startswith("/") or raw.startswith("//"):
        raise ValueError(f"absolute archive path is forbidden: {raw!r}")
    value = raw[:-1] if raw.endswith("/") else raw
    parts = value.split("/")
    if not value or any(part in ("", ".", "..") for part in parts):
        raise ValueError(f"unsafe archive path: {raw!r}")
    for part in parts:
        if part.endswith((".", " ")):
            raise ValueError(f"Windows trailing dot/space is forbidden: {raw!r}")
        if any(ord(ch) < 32 or ord(ch) == 127 or ch in '<>:"|?*' for ch in part):
            raise ValueError(f"Windows-invalid archive path component: {raw!r}")
        base = part.split(".", 1)[0].upper()
        if base in {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"}:
            raise ValueError(f"reserved Windows device name: {raw!r}")
        if len(base) == 4 and base[:3] in {"COM", "LPT"} and base[3] in "123456789":
            raise ValueError(f"reserved Windows device name: {raw!r}")
        if len(base) == 4 and base[:3] in {"COM", "LPT"} and base[3] in {"¹", "²", "³"}:
            raise ValueError(f"reserved Windows device name: {raw!r}")
    return tuple(parts)


def _register_path(path: tuple[str, ...], is_directory: bool,
                   seen: dict[str, str], files: set[str]) -> str:
    key = "/".join(path).casefold()
    if key in seen:
        raise ValueError(f"duplicate or case-colliding archive path: {'/'.join(path)}")
    for index in range(1, len(path)):
        parent = "/".join(path[:index]).casefold()
        if parent in files:
            raise ValueError("archive file is used as a parent directory")
    if not is_directory and any(existing.startswith(key + "/") for existing in seen):
        raise ValueError("archive file conflicts with an existing child path")
    seen[key] = "directory" if is_directory else "file"
    if not is_directory:
        files.add(key)
    return key


def _prepare_destination(destination: Path) -> tuple[Path, Path]:
    raw_destination = Path(os.path.abspath(destination))
    parent = raw_destination.parent
    if parent.is_symlink() or not parent.is_dir():
        raise ValueError("destination parent must be an existing real directory")
    if raw_destination.exists() or raw_destination.is_symlink():
        raise ValueError("destination must not already exist")
    staging = Path(tempfile.mkdtemp(prefix=".automindai-extract-", dir=parent))
    os.chmod(staging, 0o700)
    return raw_destination, staging


def _write_member(source: BinaryIO, target: Path, expected_size: int,
                  remaining_total: int) -> int:
    if expected_size < 0 or expected_size > MAX_FILE_BYTES:
        raise ValueError("archive member exceeds per-file size limit")
    if expected_size > remaining_total:
        raise ValueError("archive exceeds total uncompressed size limit")
    target.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    if target.parent.is_symlink():
        raise ValueError("extraction parent unexpectedly became a symlink")
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
    if hasattr(os, "O_NOFOLLOW"):
        flags |= os.O_NOFOLLOW
    descriptor = os.open(target, flags, 0o600)
    written = 0
    try:
        with os.fdopen(descriptor, "wb") as output:
            while True:
                chunk = source.read(CHUNK_SIZE)
                if not chunk:
                    break
                written += len(chunk)
                if written > expected_size or written > MAX_FILE_BYTES:
                    raise ValueError("archive member expanded beyond declared size")
                output.write(chunk)
            if written != expected_size:
                raise ValueError("archive member size does not match its metadata")
            output.flush()
            os.fsync(output.fileno())
    except Exception:
        try:
            target.unlink(missing_ok=True)
        except OSError:
            pass
        raise
    return written


def _extract_zip(archive: BinaryIO, root: Path) -> int:
    total = 0
    seen: dict[str, str] = {}
    files: set[str] = set()
    archive.seek(0)
    with zipfile.ZipFile(archive) as source:
        infos = source.infolist()
        if not infos or len(infos) > MAX_ENTRIES:
            raise ValueError("invalid ZIP entry count")
        for info in infos:
            raw = info.filename
            is_directory = info.is_dir()
            parts = _safe_member_path(raw)
            _register_path(parts, is_directory, seen, files)
            mode = (info.external_attr >> 16) & 0xFFFF
            file_type = stat.S_IFMT(mode)
            if file_type not in (0, stat.S_IFREG, stat.S_IFDIR):
                raise ValueError(f"links and special ZIP files are forbidden: {raw!r}")
            if is_directory and file_type not in (0, stat.S_IFDIR):
                raise ValueError(f"invalid ZIP directory metadata: {raw!r}")
            if not is_directory and file_type == stat.S_IFDIR:
                raise ValueError(f"invalid ZIP file metadata: {raw!r}")
            if info.flag_bits & 0x1:
                raise ValueError("encrypted ZIP entries are forbidden")
            if is_directory and info.file_size != 0:
                raise ValueError("ZIP directory entries must not contain file data")
            if info.file_size < 0 or info.file_size > MAX_FILE_BYTES:
                raise ValueError("ZIP member exceeds per-file size limit")
            if total + info.file_size > MAX_TOTAL_BYTES:
                raise ValueError("ZIP exceeds total uncompressed size limit")
            if info.file_size and (info.compress_size <= 0 or
                                   info.file_size / info.compress_size > MAX_RATIO):
                raise ValueError(f"suspicious ZIP compression ratio: {raw!r}")
            target = root.joinpath(*parts)
            if is_directory:
                target.mkdir(parents=True, exist_ok=True, mode=0o700)
                continue
            with source.open(info, "r") as stream:
                total += _write_member(stream, target, info.file_size, MAX_TOTAL_BYTES - total)
    return len(infos)


def _extract_tar(archive: BinaryIO, root: Path, compressed_size: int) -> int:
    total = 0
    count = 0
    seen: dict[str, str] = {}
    files: set[str] = set()
    archive.seek(0)
    # Streaming mode avoids materializing an attacker-controlled member table.
    with tarfile.open(fileobj=archive, mode="r|*") as source:
        for member in source:
            count += 1
            if count > MAX_ENTRIES:
                raise ValueError("TAR entry count exceeds configured limit")
            is_directory = member.isdir()
            parts = _safe_member_path(member.name)
            _register_path(parts, is_directory, seen, files)
            if not (is_directory or member.isreg()):
                raise ValueError(f"TAR links and special files are forbidden: {member.name!r}")
            if is_directory and member.size != 0:
                raise ValueError("TAR directory entries must not contain file data")
            if member.size < 0 or member.size > MAX_FILE_BYTES:
                raise ValueError("TAR member exceeds per-file size limit")
            if total + member.size > MAX_TOTAL_BYTES:
                raise ValueError("TAR exceeds total uncompressed size limit")
            if member.size and (compressed_size <= 0 or
                                (total + member.size) / compressed_size > MAX_RATIO):
                raise ValueError("TAR expansion ratio exceeds configured limit")
            target = root.joinpath(*parts)
            if is_directory:
                target.mkdir(parents=True, exist_ok=True, mode=0o700)
                continue
            stream = source.extractfile(member)
            if stream is None:
                raise ValueError(f"unable to read TAR member: {member.name!r}")
            with stream:
                total += _write_member(stream, target, member.size, MAX_TOTAL_BYTES - total)
    if count == 0:
        raise ValueError("invalid TAR entry count")
    return count

def safe_extract(archive: Path | BinaryIO, destination: Path, archive_format: str | None = None) -> int:
    """Extract ZIP or TAR/TAR.GZ from a path or an already-open seekable stream.

    When passed a stream, this function uses that exact open file description
    throughout format detection and extraction; callers can hash and rewind the
    same descriptor first to avoid path-replacement races.
    """
    owns_stream = isinstance(archive, (str, Path))
    stream: BinaryIO
    compressed_size: int
    if owns_stream:
        path = Path(archive)
        if path.is_symlink() or not path.is_file():
            raise ValueError("archive must be a regular, non-symlink file")
        compressed_size = path.stat().st_size
        stream = path.open("rb")
    else:
        stream = archive
        if not hasattr(stream, "seek") or not hasattr(stream, "read"):
            raise ValueError("archive stream must be seekable and readable")
        current = stream.tell()
        stream.seek(0, os.SEEK_END)
        compressed_size = stream.tell()
        stream.seek(current)

    staging: Path | None = None
    try:
        fmt = (archive_format or "").lower()
        if not fmt:
            stream.seek(0)
            fmt = "zip" if zipfile.is_zipfile(stream) else "tar"
        if fmt not in {"zip", "tar", "tar.gz", "tgz"}:
            raise ValueError("unsupported archive format")

        final, staging = _prepare_destination(Path(destination))
        stream.seek(0)
        count = (
            _extract_zip(stream, staging)
            if fmt == "zip"
            else _extract_tar(stream, staging, compressed_size)
        )
        if final.exists() or final.is_symlink():
            raise ValueError("destination appeared during extraction")
        os.rename(staging, final)
        staging = None
        return count
    except (zipfile.BadZipFile, zipfile.LargeZipFile, tarfile.TarError, EOFError) as exc:
        if staging is not None:
            shutil.rmtree(staging, ignore_errors=True)
        raise ValueError("archive is malformed or truncated") from exc
    except Exception:
        if staging is not None:
            shutil.rmtree(staging, ignore_errors=True)
        raise
    finally:
        if owns_stream:
            stream.close()


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("archive", type=Path)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--format", choices=("zip", "tar", "tar.gz", "tgz"))
    args = parser.parse_args()
    count = safe_extract(args.archive, args.destination, args.format)
    print(f"Safely extracted {count} archive entries")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

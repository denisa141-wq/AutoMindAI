#!/usr/bin/env python3
"""Atomic, hash-verified registry for distributable AutoMindAI artifacts.

Builds reserve a channel before work starts. Only the most recently started
build for that channel may advance its current pointer after validation passes.
This prevents a slow, stale build from replacing a newer successful release.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import re
import uuid
from contextlib import contextmanager
from datetime import datetime, timezone

SCHEMA_VERSION = 1
SUPPORTED = {"apk", "aab", "exe", "msi", "deb", "rpm", "appimage", "zip", "dmg", "bin", "so", "dylib"}
PLATFORMS = {"android", "windows", "linux", "macos"}
VERSION_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+\-]{0,63}$")
CHANNEL_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+\-]{0,47}$")


def _now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def _slot(platform: str, channel: str) -> str:
    # Preserve the Stage40/41 key for the legacy default channel.
    return platform if channel == "default" else f"{platform}:{channel}"


def _validate_build_metadata(platform: str, version: str, channel: str) -> None:
    if platform not in PLATFORMS:
        raise ValueError(f"Unsupported platform: {platform}")
    if not VERSION_RE.fullmatch(version) or ".." in version:
        raise ValueError("Version must be 1-64 safe filename characters and cannot contain '..'")
    if not CHANNEL_RE.fullmatch(channel) or ".." in channel:
        raise ValueError("Channel must be 1-48 safe filename characters and cannot contain '..'")


@contextmanager
def _exclusive_registry_lock(root: Path):
    """Serialize registry updates across simultaneous platform builds."""
    root.mkdir(parents=True, exist_ok=True)
    lock_path = root / "registry.lock"
    with lock_path.open("a+b") as stream:
        if os.name == "nt":
            import msvcrt
            stream.seek(0, os.SEEK_END)
            if stream.tell() == 0:
                stream.write(b"\0")
                stream.flush()
            stream.seek(0)
            msvcrt.locking(stream.fileno(), msvcrt.LK_LOCK, 1)
            try:
                yield
            finally:
                stream.seek(0)
                msvcrt.locking(stream.fileno(), msvcrt.LK_UNLCK, 1)
        else:
            import fcntl
            fcntl.flock(stream.fileno(), fcntl.LOCK_EX)
            try:
                yield
            finally:
                fcntl.flock(stream.fileno(), fcntl.LOCK_UN)


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _load(path: Path) -> dict:
    if not path.exists():
        return {"schema_version": SCHEMA_VERSION, "artifacts": [], "current": {}, "builds": {}, "latest_builds": {}}
    data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("schema_version") != SCHEMA_VERSION or not isinstance(data.get("artifacts"), list):
        raise ValueError("Unsupported or corrupt artifact registry schema")
    if any(not isinstance(item, dict) for item in data["artifacts"]):
        raise ValueError("Artifact registry contains a malformed record")
    if not isinstance(data.get("current", {}), dict) or any(
        not isinstance(key, str) or not isinstance(value, str)
        for key, value in data.get("current", {}).items()
    ):
        raise ValueError("Invalid current-artifact index")
    data.setdefault("current", {})
    data.setdefault("builds", {})
    data.setdefault("latest_builds", {})
    if not isinstance(data["builds"], dict) or any(
        not isinstance(key, str) or not isinstance(value, dict)
        for key, value in data["builds"].items()
    ):
        raise ValueError("Invalid build history")
    if not isinstance(data["latest_builds"], dict) or any(
        not isinstance(key, str) or not isinstance(value, str)
        for key, value in data["latest_builds"].items()
    ):
        raise ValueError("Invalid latest-build index")
    return data


def _atomic_json(path: Path, data: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix=path.name + ".", suffix=".tmp", dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as stream:
            json.dump(data, stream, ensure_ascii=False, indent=2, sort_keys=True)
            stream.write("\n")
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temp_name, path)
    except Exception:
        try:
            os.unlink(temp_name)
        except OSError:
            pass
        raise



def _migrate_legacy_current_slots(data: dict, platform: str) -> None:
    """Move Stage40/41 platform-only current pointers into explicit channels."""
    legacy_id = data["current"].get(platform)
    if not legacy_id:
        return
    record = next((item for item in data["artifacts"] if item.get("id") == legacy_id), None)
    if not record:
        return
    filename = str(record.get("filename", "")).lower()
    suffix = Path(filename).suffix.lower()
    if platform == "android":
        if suffix == ".aab":
            channel = "release-aab"
        elif "release" in filename:
            channel = "release-apk"
        elif "debug" in filename or suffix == ".apk":
            channel = "debug-apk"
        else:
            channel = "android-package"
    elif platform in {"windows", "linux", "macos"}:
        channel = "desktop"
    else:
        return
    record["channel"] = channel
    record.setdefault("publication", "current")
    data["current"][_slot(platform, channel)] = legacy_id
    del data["current"][platform]

def begin_build(args: argparse.Namespace) -> int:
    platform = str(args.platform).lower()
    version = str(args.version).strip()
    channel = str(args.channel or "default").strip()
    _validate_build_metadata(platform, version, channel)
    root = Path(args.registry_dir).expanduser().resolve()
    registry_path = root / "registry.json"
    build_id = uuid.uuid4().hex
    slot = _slot(platform, channel)
    record = {
        "build_id": build_id,
        "platform": platform,
        "channel": channel,
        "version": version,
        "source_revision": args.source_revision or "unknown",
        "started_at": _now(),
        "state": "building",
    }
    with _exclusive_registry_lock(root):
        data = _load(registry_path)
        _migrate_legacy_current_slots(data, platform)
        data["builds"][build_id] = record
        data["latest_builds"][slot] = build_id
        _atomic_json(registry_path, data)
    if args.ticket_file:
        ticket_path = Path(args.ticket_file).expanduser().resolve()
        ticket_path.parent.mkdir(parents=True, exist_ok=True)
        _atomic_json(ticket_path, {"build_id": build_id, "platform": platform, "channel": channel, "version": version})
    print(json.dumps(record, ensure_ascii=False))
    return 0


def finish_build(args: argparse.Namespace) -> int:
    root = Path(args.registry_dir).expanduser().resolve()
    registry_path = root / "registry.json"
    with _exclusive_registry_lock(root):
        data = _load(registry_path)
        record = data["builds"].get(args.build_id)
        if not record:
            raise ValueError(f"Unknown build id: {args.build_id}")
        state = record.get("state", "building")
        if state in {"published", "superseded", "failed", "cancelled"}:
            raise ValueError(f"A closed build ticket cannot be changed: {state}")
        record["state"] = args.status
        record["finished_at"] = _now()
        _atomic_json(registry_path, data)
    print(json.dumps(record, ensure_ascii=False))
    return 0


def register(args: argparse.Namespace) -> int:
    source = Path(args.file).expanduser().resolve(strict=True)
    if not source.is_file() or source.stat().st_size <= 0:
        raise ValueError("Artifact must be a non-empty regular file")
    platform = str(args.platform).lower()
    version = str(args.version).strip()
    channel = str(args.channel or "default").strip()
    _validate_build_metadata(platform, version, channel)
    ext = source.suffix.lower().lstrip(".")
    # Linux/macOS executable targets normally have no filename extension.
    if ext not in SUPPORTED and not (not ext and platform in {"linux", "macos"}):
        raise ValueError(f"Unsupported artifact extension: .{ext}")
    if args.validation not in {"pending", "passed", "failed"}:
        raise ValueError("validation must be pending, passed, or failed")

    build_id = args.build_id
    if args.build_id_file:
        ticket_data = json.loads(Path(args.build_id_file).expanduser().read_text(encoding="utf-8"))
        file_build_id = ticket_data.get("build_id") if isinstance(ticket_data, dict) else None
        if not isinstance(file_build_id, str) or not file_build_id:
            raise ValueError("Build ticket file does not contain a valid build_id")
        if build_id and build_id != file_build_id:
            raise ValueError("Conflicting build ids were provided")
        build_id = file_build_id

    root = Path(args.registry_dir).expanduser().resolve()
    registry_path = root / "registry.json"
    slot = _slot(platform, channel)

    with _exclusive_registry_lock(root):
        data = _load(registry_path)
        build_record = None
        is_latest_build = True
        if build_id:
            build_record = data["builds"].get(build_id)
            if not build_record:
                raise ValueError(f"Unknown build id: {build_id}")
            if (build_record.get("platform"), build_record.get("channel"), build_record.get("version")) != (platform, channel, version):
                raise ValueError("Artifact metadata does not match its build ticket")
            ticket_state = build_record.get("state", "building")
            if ticket_state in {"published", "superseded", "failed", "cancelled"}:
                raise ValueError(f"Cannot register an artifact for a closed build ticket: {ticket_state}")
            is_latest_build = data["latest_builds"].get(slot) == build_id

        digest = _sha256(source)
        # Include the build ticket in record identity so byte-identical outputs
        # from different generations retain separate provenance/history rows.
        build_suffix = f"-{build_id[:8]}" if build_id else ""
        artifact_id = f"{platform}-{channel}-{version}-{digest[:16]}{build_suffix}"
        relative = Path("artifacts") / platform / channel / version / f"{digest[:12]}-{source.name}"
        destination = root / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        if destination.exists() and _sha256(destination) != digest:
            raise ValueError("Destination collision with different content; refusing overwrite")
        if not destination.exists():
            temp_copy = destination.with_name(destination.name + ".tmp")
            try:
                shutil.copy2(source, temp_copy)
                if _sha256(temp_copy) != digest:
                    raise ValueError("Copied artifact hash mismatch")
                os.replace(temp_copy, destination)
            finally:
                if temp_copy.exists():
                    temp_copy.unlink()

        existing = next((a for a in data["artifacts"] if a.get("id") == artifact_id), None)
        requested_validation = args.validation
        validation = requested_validation
        # Identical bytes already validated successfully remain validated.
        if existing and existing.get("validation") == "passed" and validation != "passed":
            validation = "passed"

        if requested_validation == "passed":
            publication = "current" if is_latest_build else "superseded"
        elif validation == "passed":
            publication = "already-verified"
        else:
            publication = requested_validation

        record = {
            "id": artifact_id,
            "platform": platform,
            "channel": channel,
            "version": version,
            "filename": source.name,
            "path": relative.as_posix(),
            "size_bytes": destination.stat().st_size,
            "sha256": digest,
            "source_revision": args.source_revision or (build_record or {}).get("source_revision") or "unknown",
            "validation": validation,
            "build_id": build_id or "",
            "publication": publication,
            "registered_at": _now(),
        }
        data["artifacts"] = [a for a in data["artifacts"] if a.get("id") != artifact_id]
        data["artifacts"].append(record)

        if requested_validation == "passed" and is_latest_build:
            data["current"][slot] = artifact_id
        elif requested_validation == "passed" and not build_id:
            # Backward-compatible direct CLI publication without a build ticket.
            data["current"][slot] = artifact_id

        if build_record is not None:
            if requested_validation == "failed":
                build_record["state"] = "failed"
            elif requested_validation == "passed":
                build_record["state"] = "published" if is_latest_build else "superseded"
            else:
                build_record["state"] = "artifact_pending"
            build_record["finished_at"] = _now() if requested_validation != "pending" else ""
            build_record["artifact_id"] = artifact_id

        _atomic_json(registry_path, data)
    print(json.dumps(record, ensure_ascii=False, indent=2))
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--registry-dir", default="build-artifacts")
    parser.add_argument("--best-effort", action="store_true",
                        help="log registry errors without failing the surrounding build")
    sub = parser.add_subparsers(dest="command", required=True)

    begin = sub.add_parser("begin-build")
    begin.add_argument("--platform", required=True, choices=sorted(PLATFORMS))
    begin.add_argument("--version", required=True)
    begin.add_argument("--channel", default="default")
    begin.add_argument("--source-revision", default="unknown")
    begin.add_argument("--ticket-file", default="")

    finish = sub.add_parser("finish-build")
    finish.add_argument("--build-id", required=True)
    finish.add_argument("--status", required=True, choices=["failed", "cancelled"])

    reg = sub.add_parser("register")
    reg.add_argument("--file", required=True)
    reg.add_argument("--platform", required=True, choices=sorted(PLATFORMS))
    reg.add_argument("--version", required=True)
    reg.add_argument("--channel", default="default")
    reg.add_argument("--build-id", default="")
    reg.add_argument("--build-id-file", default="")
    reg.add_argument("--source-revision", default="unknown")
    reg.add_argument("--validation", choices=["pending", "passed", "failed"], default="pending")
    sub.add_parser("list")
    args = parser.parse_args()

    try:
        if args.command in {"begin-build", "finish-build", "register"}:
            if args.command == "begin-build":
                return begin_build(args)
            if args.command == "finish-build":
                return finish_build(args)
            return register(args)
        root = Path(args.registry_dir).expanduser().resolve()
        print(json.dumps(_load(root / "registry.json"), ensure_ascii=False, indent=2))
        return 0
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        if args.best_effort:
            print(f"artifact_registry: warning (best effort): {exc}", file=sys.stderr)
            return 0
        raise


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"artifact_registry: {exc}", file=sys.stderr)
        raise SystemExit(2)

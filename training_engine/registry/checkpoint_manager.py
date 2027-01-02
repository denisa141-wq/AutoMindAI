"""Candidate-only adapter registry with integrity manifests and Ed25519 owner approval."""
from datetime import datetime, timezone
from pathlib import Path
import hashlib, json, os, re, shutil, stat, uuid
from filelock import FileLock

from training_engine.approval import approval_message, verify_signature

_VERSION = re.compile(r"^v\d{8}_\d{6}_[a-f0-9]{8}$")
_BASE = "base"
_BASE_DIGEST = hashlib.sha256(b"base model without adapter").hexdigest()
_MAX_INDEX_BYTES = 4 * 1024 * 1024
_MAX_MANIFEST_BYTES = 1024 * 1024


def _check_trusted_metadata(info, label: str, *, directory: bool = False) -> None:
    if stat.S_ISLNK(info.st_mode):
        raise RuntimeError(f"{label} must not be a symlink")
    expected_type = stat.S_ISDIR(info.st_mode) if directory else stat.S_ISREG(info.st_mode)
    if not expected_type:
        kind = "directory" if directory else "regular file"
        raise RuntimeError(f"{label} must be a {kind}")
    get_effective_uid = getattr(os, "geteuid", None)
    if get_effective_uid is not None and info.st_uid != get_effective_uid():
        raise RuntimeError(f"{label} has an unexpected owner")
    if info.st_mode & (stat.S_IWGRP | stat.S_IWOTH):
        raise RuntimeError(f"{label} is writable by another user")


def _open_regular_file(path: Path, label: str) -> int:
    descriptor = None
    parent_descriptor = None
    no_follow = getattr(os, "O_NOFOLLOW", 0)
    flags = os.O_RDONLY | getattr(os, "O_BINARY", 0) | no_follow
    flags |= getattr(os, "O_NONBLOCK", 0) | getattr(os, "O_CLOEXEC", 0)
    try:
        absolute = Path(os.path.abspath(os.fspath(path)))
        if (
            os.open in os.supports_dir_fd
            and hasattr(os, "O_DIRECTORY")
            and no_follow
        ):
            # Pin every parent component. Checking only path.parent.lstat()
            # leaves ancestor symlinks and directory swaps between lstat/open.
            directory_flags = (
                os.O_RDONLY | os.O_DIRECTORY | no_follow
                | getattr(os, "O_CLOEXEC", 0)
            )
            parent_descriptor = os.open(
                absolute.anchor or os.sep, directory_flags
            )
            for component in absolute.parts[1:-1]:
                next_descriptor = os.open(
                    component, directory_flags, dir_fd=parent_descriptor
                )
                if not stat.S_ISDIR(os.fstat(next_descriptor).st_mode):
                    os.close(next_descriptor)
                    raise RuntimeError(f"{label} parent is not a directory")
                os.close(parent_descriptor)
                parent_descriptor = next_descriptor
            _check_trusted_metadata(
                os.fstat(parent_descriptor), f"{label} parent", directory=True
            )
            descriptor = os.open(
                absolute.name, flags, dir_fd=parent_descriptor
            )
        else:
            # Conservative compatibility path for platforms without dir_fd
            # and O_NOFOLLOW. The opened inode is checked against lstat below.
            parent_info = absolute.parent.lstat()
            _check_trusted_metadata(parent_info, f"{label} parent", directory=True)
            before = absolute.lstat()
            _check_trusted_metadata(before, label)
            descriptor = os.open(absolute, flags)
            opened = os.fstat(descriptor)
            if (before.st_dev, before.st_ino) != (opened.st_dev, opened.st_ino):
                raise RuntimeError(f"{label} changed during secure open")

        opened = os.fstat(descriptor)
        _check_trusted_metadata(opened, label)
        if not stat.S_ISREG(opened.st_mode):
            raise RuntimeError(f"{label} must be a regular file")
        result = descriptor
        descriptor = None
        return result
    except RuntimeError:
        raise
    except OSError as exc:
        raise RuntimeError(f"{label} contains a symlink or unsafe path component") from exc
    finally:
        if descriptor is not None:
            os.close(descriptor)
        if parent_descriptor is not None:
            os.close(parent_descriptor)


def _read_regular_file(path: Path, max_bytes: int, label: str) -> bytes:
    descriptor = _open_regular_file(path, label)
    try:
        if os.fstat(descriptor).st_size > max_bytes:
            raise RuntimeError(f"{label} exceeds the size limit")
        with os.fdopen(descriptor, "rb", closefd=False) as stream:
            data = stream.read(max_bytes + 1)
        if len(data) > max_bytes:
            raise RuntimeError(f"{label} exceeds the size limit")
        return data
    finally:
        os.close(descriptor)


def _hash_regular_file(path: Path, label: str) -> str:
    descriptor = _open_regular_file(path, label)
    try:
        digest = hashlib.sha256()
        with os.fdopen(descriptor, "rb", closefd=False) as stream:
            for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(chunk)
        return digest.hexdigest()
    finally:
        os.close(descriptor)


class CheckpointManager:
    def __init__(self, root: Path, approval_public_key: Path | None = None):
        self.root = Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True)
        self.approval_public_key = Path(approval_public_key) if approval_public_key is not None else None
        self.index = self.root / "index.json"
        self.sequence_file = self.root / "approval-sequence.json"
        self.sequence_marker = self.root / ".approval-sequence.initialized"
        self.lock = FileLock(str(self.root / ".registry.lock"), timeout=30)
        with self.lock:
            if self.index.is_symlink():
                raise RuntimeError("registry index must not be a symlink")
            if not self.index.exists():
                self._atomic(self.index, [])
            self._initialize_sequence_state()

    @staticmethod
    def _atomic(path: Path, payload) -> None:
        temp = path.with_name(f".{path.name}.{uuid.uuid4().hex}.tmp")
        try:
            with temp.open("x", encoding="utf-8") as stream:
                json.dump(payload, stream, ensure_ascii=False, indent=2, allow_nan=False)
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(temp, path)
        finally:
            temp.unlink(missing_ok=True)

    def _load(self) -> list[dict]:
        try:
            raw = _read_regular_file(self.index, _MAX_INDEX_BYTES, "registry index")
            data = json.loads(raw.decode("utf-8"))
        except RuntimeError:
            raise
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise RuntimeError("registry index is corrupt") from exc
        if not isinstance(data, list):
            raise RuntimeError("registry index must be a list")
        seen = set()
        for item in data:
            if not isinstance(item, dict):
                raise RuntimeError("registry entry must be an object")
            version = item.get("version")
            if not isinstance(version, str) or not _VERSION.fullmatch(version) or version in seen:
                raise RuntimeError("registry contains an invalid or duplicate version")
            if item.get("path") != str(self.root / version):
                raise RuntimeError("registry path is non-canonical")
            seen.add(version)
        return data

    @staticmethod
    def _manifest(directory: Path) -> dict:
        try:
            _check_trusted_metadata(directory.lstat(), "candidate root", directory=True)
        except RuntimeError as exc:
            raise ValueError(str(exc)) from exc
        files = {}
        for item in sorted(directory.rglob("*")):
            info = item.lstat()
            if stat.S_ISLNK(info.st_mode) or not (stat.S_ISREG(info.st_mode) or stat.S_ISDIR(info.st_mode)):
                raise ValueError("candidate contains a symlink or special file")
            try:
                _check_trusted_metadata(info, "candidate directory" if stat.S_ISDIR(info.st_mode) else "candidate file",
                                        directory=stat.S_ISDIR(info.st_mode))
            except RuntimeError as exc:
                raise ValueError(str(exc)) from exc
            if stat.S_ISREG(info.st_mode) and item != directory / "manifest.sha256.json":
                files[item.relative_to(directory).as_posix()] = _hash_regular_file(item, "candidate payload")
        if not files:
            raise ValueError("candidate contains no regular files")
        return files

    @classmethod
    def _verify(cls, directory: Path) -> bool:
        try:
            manifest_path = directory / "manifest.sha256.json"
            raw_manifest = _read_regular_file(
                manifest_path, _MAX_MANIFEST_BYTES, "checkpoint manifest")
            expected = json.loads(raw_manifest.decode("utf-8"))
            return isinstance(expected, dict) and bool(expected) and cls._manifest(directory) == expected
        except (OSError, RuntimeError, ValueError, json.JSONDecodeError):
            return False

    def register(self, adapter_path: Path, metrics: dict, base_model: str) -> str:
        source = Path(adapter_path)
        if source.is_symlink():
            raise ValueError("adapter directory must not be a symlink")
        src = source.resolve()
        if not src.is_dir() or not any(src.iterdir()):
            raise ValueError("adapter directory is missing or empty")
        if not isinstance(base_model, str) or not base_model.strip():
            raise ValueError("base_model is required")
        if not isinstance(metrics, dict):
            raise ValueError("metrics must be an object")
        try:
            json.dumps(metrics, allow_nan=False)
        except (TypeError, ValueError) as exc:
            raise ValueError("metrics must be finite JSON data") from exc
        version = "v" + datetime.now(timezone.utc).strftime("%Y%m%d_%H%M%S_") + uuid.uuid4().hex[:8]
        dest = self.root / version
        with self.lock:
            previous = self._load()
            copied = False
            try:
                shutil.copytree(src, dest, symlinks=True)
                copied = True
                self._atomic(dest / "manifest.sha256.json", self._manifest(dest))
                entry = {
                    "version": version,
                    "base_model": base_model.strip(),
                    "metrics": metrics,
                    "path": str(dest),
                    "created_at": datetime.now(timezone.utc).isoformat(),
                    "state": "candidate",
                }
                self._atomic(self.index, [*previous, entry])
                return version
            except Exception:
                self._atomic(self.index, previous)
                if copied:
                    shutil.rmtree(dest, ignore_errors=True)
                raise

    def _validated(self, version: str) -> Path:
        if not isinstance(version, str) or not _VERSION.fullmatch(version):
            raise ValueError("invalid checkpoint version")
        entry = next((x for x in self._load() if x["version"] == version), None)
        if entry is None:
            raise ValueError("version not found")
        path = (self.root / version).resolve()
        if path.parent != self.root or entry["path"] != str(path) or not path.is_dir():
            raise RuntimeError("checkpoint path invalid")
        if not self._verify(path):
            raise RuntimeError("checkpoint integrity verification failed")
        return path

    def _digest(self, version: str, action: str) -> tuple[Path | None, str]:
        if action == "deactivate":
            if version != _BASE:
                raise ValueError("deactivate applies only to version 'base'")
            return None, _BASE_DIGEST
        path = self._validated(version)
        return path, hashlib.sha256(_read_regular_file(
            path / "manifest.sha256.json", _MAX_MANIFEST_BYTES, "checkpoint manifest")).hexdigest()

    def _initialize_sequence_state(self) -> None:
        """Migrate old registries once, then fail closed if replay state disappears."""
        marker_exists = self.sequence_marker.exists() or self.sequence_marker.is_symlink()
        sequence_exists = self.sequence_file.exists() or self.sequence_file.is_symlink()
        if marker_exists and not sequence_exists:
            raise RuntimeError("approval sequence state is missing; owner approval is disabled")
        if not marker_exists and not sequence_exists:
            # One-time migration from registries created before the independent
            # monotonic counter existed. Preserve their current schema-v2 sequence.
            sequence = 0
            active_file = self.root / "active.json"
            if active_file.exists() or active_file.is_symlink():
                try:
                    active = json.loads(_read_regular_file(
                        active_file, 64 * 1024, "active checkpoint metadata"
                    ).decode("utf-8"))
                except (UnicodeDecodeError, json.JSONDecodeError) as exc:
                    raise RuntimeError("active checkpoint metadata is corrupt or unsafe") from exc
                if not isinstance(active, dict):
                    raise RuntimeError("active checkpoint metadata is invalid")
                if active.get("schema_version") == 2:
                    sequence = active.get("sequence")
                    if type(sequence) is not int or sequence < 0:
                        raise RuntimeError("active checkpoint sequence is invalid")
                elif active.get("schema_version") == 1:
                    # Legacy approvals had no sequence; consume the first slot
                    # so a legacy signature cannot be replayed after migration.
                    sequence = 1
                else:
                    raise RuntimeError("active checkpoint metadata schema is invalid")
            elif self._load():
                # A non-empty registry can have outstanding approval payloads.
                # If active.json and both replay-state files disappear together,
                # do not mistake the damaged registry for a first-time migration.
                raise RuntimeError(
                    "approval sequence state is missing for a non-empty registry; owner approval is disabled"
                )
            self._atomic(self.sequence_file, {"schema_version": 1, "sequence": sequence})
            self._atomic(self.sequence_marker, {"schema_version": 1, "initialized": True})
            return
        if not marker_exists and sequence_exists:
            # Recover a missing marker only after validating the durable counter.
            # Do not call _read_sequence_state here: it intentionally requires the marker.
            self._read_sequence_counter()
            self._atomic(self.sequence_marker, {"schema_version": 1, "initialized": True})
        else:
            self._read_sequence_state()

    def _read_sequence_counter(self) -> int:
        """Validate the durable counter independently of its one-time marker."""
        if self.sequence_file.is_symlink():
            raise RuntimeError("approval sequence state must not be a symlink")
        try:
            state = json.loads(_read_regular_file(
                self.sequence_file, 4096, "approval sequence state"
            ).decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise RuntimeError("approval sequence state is corrupt") from exc
        if not isinstance(state, dict) or type(state.get("schema_version")) is not int or state.get("schema_version") != 1:
            raise RuntimeError("approval sequence state schema is invalid")
        sequence = state.get("sequence")
        if type(sequence) is not int or sequence < 0:
            raise RuntimeError("approval sequence is invalid")
        return sequence

    def _read_sequence_state(self) -> int:
        if self.sequence_marker.is_symlink():
            raise RuntimeError("approval sequence marker must not be a symlink")
        try:
            marker = json.loads(_read_regular_file(
                self.sequence_marker, 4096, "approval sequence marker"
            ).decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise RuntimeError("approval sequence marker is corrupt") from exc
        if not isinstance(marker, dict) or type(marker.get("schema_version")) is not int or marker.get("schema_version") != 1 or marker.get("initialized") is not True:
            raise RuntimeError("approval sequence marker is invalid")
        return self._read_sequence_counter()

    def _sequence(self) -> int:
        """Monotonic counter independent from active.json, preventing pointer deletion replay."""
        sequence = self._read_sequence_state()
        active_file = self.root / "active.json"
        if not active_file.exists() and not active_file.is_symlink():
            if sequence > 0:
                raise RuntimeError("active checkpoint pointer is missing; owner approval is disabled")
            return sequence
        try:
            active = json.loads(_read_regular_file(
                active_file, 64 * 1024, "active checkpoint metadata"
            ).decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise RuntimeError("active checkpoint metadata is corrupt or unsafe") from exc
        if not isinstance(active, dict):
            raise RuntimeError("active checkpoint metadata is invalid")
        active_schema = active.get("schema_version")
        if active_schema not in (1, 2):
            raise RuntimeError("active checkpoint metadata schema is invalid")
        active_sequence = active.get("sequence", 0) if active_schema == 2 else 1
        if type(active_sequence) is not int or active_sequence < 0 or active_sequence > sequence:
            raise RuntimeError("active checkpoint sequence is ahead of the approval counter")
        return sequence

    def approval_request(self, version: str, action: str = "activate") -> bytes:
        """Return the exact payload the owner must sign for the next change."""
        with self.lock:
            _, digest = self._digest(version, action)
            return approval_message(action, version, digest, self._sequence() + 1)

    def _set_active(self, version: str, signature: str, action: str) -> str | None:
        if self.approval_public_key is None:
            raise PermissionError("owner public key is not configured; activation is disabled")
        with self.lock:
            path, digest = self._digest(version, action)
            sequence = self._sequence() + 1
            message = approval_message(action, version, digest, sequence)
            if not verify_signature(self.approval_public_key, message, signature):
                raise PermissionError(f"valid owner signature for this exact checkpoint is required for {action}")
            # Consume the sequence before changing active.json. A crash can skip
            # a sequence, but can never make an already accepted signature valid again.
            self._atomic(self.sequence_file, {"schema_version": 1, "sequence": sequence})
            self._atomic(self.root / "active.json", {
                "schema_version": 2,
                "sequence": sequence,
                "action": action,
                "version": version,
                "path": None if path is None else str(path),
                "manifest_sha256": digest,
                "signature": signature,
            })
            return None if path is None else str(path)

    def activate(self, version: str, signature: str) -> str:
        return self._set_active(version, signature, "activate")

    def rollback(self, version: str, signature: str) -> str:
        return self._set_active(version, signature, "rollback")

    def deactivate(self, signature: str) -> None:
        """Owner-approved return to the base model without any adapter."""
        self._set_active(_BASE, signature, "deactivate")

    def active_path(self):
        with self.lock:
            active_file = self.root / "active.json"
            try:
                pointer_info = active_file.lstat()
            except FileNotFoundError:
                if self._sequence() > 0:
                    raise RuntimeError("active checkpoint pointer is missing; refusing silent fallback")
                return None
            except OSError as exc:
                raise RuntimeError("active checkpoint metadata cannot be inspected") from exc
            if stat.S_ISLNK(pointer_info.st_mode):
                raise RuntimeError("active checkpoint pointer must not be a symlink")
            if not stat.S_ISREG(pointer_info.st_mode):
                raise RuntimeError("active checkpoint pointer must be a regular file")
            max_pointer_bytes = 64 * 1024
            if pointer_info.st_size > max_pointer_bytes:
                raise RuntimeError("active checkpoint metadata is too large")
            try:
                raw_pointer = _read_regular_file(
                    active_file, max_pointer_bytes, "active checkpoint metadata")
                active = json.loads(raw_pointer.decode("utf-8"))
            except (UnicodeDecodeError, json.JSONDecodeError) as exc:
                raise RuntimeError("active checkpoint metadata is corrupt or unsafe") from exc
            if not isinstance(active, dict):
                raise RuntimeError("active checkpoint metadata is invalid")
            schema_version = active.get("schema_version")
            if isinstance(schema_version, bool) or not isinstance(schema_version, int) or schema_version not in (1, 2):
                raise RuntimeError("active checkpoint metadata schema is invalid")
            action = active.get("action")
            if not isinstance(action, str) or action not in {"activate", "rollback", "deactivate"}:
                raise RuntimeError("active checkpoint approval action is invalid")
            if self.approval_public_key is None:
                raise PermissionError("owner public key is not configured; active checkpoint cannot be trusted")
            version = active.get("version")
            sequence = active.get("sequence") if schema_version == 2 else None
            if schema_version == 2 and type(sequence) is not int:
                raise RuntimeError("active checkpoint sequence is invalid")
            path, manifest_digest = self._digest(version, action)
            if active.get("path") != (None if path is None else str(path)):
                raise RuntimeError("active checkpoint path invalid")
            if active.get("manifest_sha256") != manifest_digest:
                raise RuntimeError("active checkpoint manifest digest changed")
            signature = active.get("signature")
            message = approval_message(action, version, manifest_digest, sequence)
            if not isinstance(signature, str) or not verify_signature(
                self.approval_public_key, message, signature
            ):
                raise PermissionError("active checkpoint owner signature is invalid")
            return None if path is None else str(path)

    def version_info(self, version: str) -> dict:
        """Return metadata only after the candidate path and payload manifest validate."""
        with self.lock:
            path = self._validated(version)
            entry = next((item for item in self._load() if item["version"] == version), None)
            if entry is None or entry.get("path") != str(path):
                raise ValueError("version not found")
            return dict(entry)

    def list_versions(self):
        with self.lock:
            return [entry["version"] for entry in self._load()]

"""Candidate-only adapter registry with integrity manifests and Ed25519 owner approval."""
from datetime import datetime, timezone
from pathlib import Path
import hashlib, json, os, re, shutil, stat, uuid
from filelock import FileLock

from training_engine.approval import approval_message, verify_signature

_VERSION = re.compile(r"^v\d{8}_\d{6}_[a-f0-9]{8}$")
_MAX_INDEX_BYTES = 4 * 1024 * 1024
_MAX_MANIFEST_BYTES = 1024 * 1024


class CheckpointManager:
    def __init__(self, root: Path, approval_public_key: Path | None = None):
        self.root = Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True)
        self.approval_public_key = Path(approval_public_key) if approval_public_key is not None else None
        self.index = self.root / "index.json"
        self.lock = FileLock(str(self.root / ".registry.lock"), timeout=30)
        with self.lock:
            if self.index.is_symlink():
                raise RuntimeError("registry index must not be a symlink")
            if not self.index.exists():
                self._atomic(self.index, [])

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
            info = self.index.lstat()
            if stat.S_ISLNK(info.st_mode):
                raise RuntimeError("registry index must not be a symlink")
            if not stat.S_ISREG(info.st_mode) or info.st_size > _MAX_INDEX_BYTES:
                raise RuntimeError("registry index file type or size is invalid")
            data = json.loads(self.index.read_text(encoding="utf-8"))
        except RuntimeError:
            raise
        except (OSError, json.JSONDecodeError) as exc:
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
        files = {}
        for item in sorted(directory.rglob("*")):
            info = item.lstat()
            if stat.S_ISLNK(info.st_mode) or not (stat.S_ISREG(info.st_mode) or stat.S_ISDIR(info.st_mode)):
                raise ValueError("candidate contains a symlink or special file")
            if stat.S_ISREG(info.st_mode) and item != directory / "manifest.sha256.json":
                digest = hashlib.sha256()
                with item.open("rb") as stream:
                    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
                        digest.update(chunk)
                files[item.relative_to(directory).as_posix()] = digest.hexdigest()
        if not files:
            raise ValueError("candidate contains no regular files")
        return files

    @classmethod
    def _verify(cls, directory: Path) -> bool:
        try:
            manifest_path = directory / "manifest.sha256.json"
            manifest_info = manifest_path.lstat()
            if (stat.S_ISLNK(manifest_info.st_mode) or
                    not stat.S_ISREG(manifest_info.st_mode) or
                    manifest_info.st_size > _MAX_MANIFEST_BYTES):
                return False
            expected = json.loads(manifest_path.read_text(encoding="utf-8"))
            return isinstance(expected, dict) and bool(expected) and cls._manifest(directory) == expected
        except (OSError, ValueError, json.JSONDecodeError):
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

    def approval_request(self, version: str, action: str = "activate") -> bytes:
        """Return the exact payload the owner must sign for this candidate snapshot."""
        with self.lock:
            path = self._validated(version)
            manifest_digest = hashlib.sha256((path / "manifest.sha256.json").read_bytes()).hexdigest()
            return approval_message(action, version, manifest_digest)

    def _set_active(self, version: str, signature: str, action: str) -> str:
        if self.approval_public_key is None:
            raise PermissionError("owner public key is not configured; activation is disabled")
        with self.lock:
            path = self._validated(version)
            manifest_digest = hashlib.sha256((path / "manifest.sha256.json").read_bytes()).hexdigest()
            message = approval_message(action, version, manifest_digest)
            if not verify_signature(self.approval_public_key, message, signature):
                raise PermissionError(f"valid owner signature for this exact checkpoint is required for {action}")
            self._atomic(self.root / "active.json", {
                "schema_version": 1,
                "action": action,
                "version": version,
                "path": str(path),
                "manifest_sha256": manifest_digest,
                "signature": signature,
            })
            return str(path)

    def activate(self, version: str, signature: str) -> str:
        return self._set_active(version, signature, "activate")

    def rollback(self, version: str, signature: str) -> str:
        return self._set_active(version, signature, "rollback")

    def active_path(self):
        with self.lock:
            active_file = self.root / "active.json"
            try:
                pointer_info = active_file.lstat()
            except FileNotFoundError:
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
            # Open without following symlinks and without blocking on a FIFO
            # if the path is swapped between lstat() and open().
            open_flags = os.O_RDONLY | getattr(os, "O_BINARY", 0)
            open_flags |= getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_NONBLOCK", 0)
            try:
                pointer_fd = os.open(active_file, open_flags)
                with os.fdopen(pointer_fd, "rb") as pointer_stream:
                    opened_info = os.fstat(pointer_stream.fileno())
                    if not stat.S_ISREG(opened_info.st_mode):
                        raise RuntimeError("active checkpoint pointer must be a regular file")
                    if opened_info.st_size > max_pointer_bytes:
                        raise RuntimeError("active checkpoint metadata is too large")
                    raw_pointer = pointer_stream.read(max_pointer_bytes + 1)
                if len(raw_pointer) > max_pointer_bytes:
                    raise RuntimeError("active checkpoint metadata is too large")
                active = json.loads(raw_pointer.decode("utf-8"))
            except (OSError, UnicodeDecodeError, json.JSONDecodeError) as exc:
                raise RuntimeError("active checkpoint metadata is corrupt or unsafe") from exc
            if not isinstance(active, dict):
                raise RuntimeError("active checkpoint metadata is invalid")
            schema_version = active.get("schema_version")
            if isinstance(schema_version, bool) or not isinstance(schema_version, int) or schema_version != 1:
                raise RuntimeError("active checkpoint metadata schema is invalid")
            action = active.get("action")
            if not isinstance(action, str) or action not in {"activate", "rollback"}:
                raise RuntimeError("active checkpoint approval action is invalid")
            if self.approval_public_key is None:
                raise PermissionError("owner public key is not configured; active checkpoint cannot be trusted")
            version = active.get("version")
            path = self._validated(version)
            if active.get("path") != str(path):
                raise RuntimeError("active checkpoint path invalid")
            manifest_digest = hashlib.sha256(
                (path / "manifest.sha256.json").read_bytes()
            ).hexdigest()
            if active.get("manifest_sha256") != manifest_digest:
                raise RuntimeError("active checkpoint manifest digest changed")
            signature = active.get("signature")
            message = approval_message(action, version, manifest_digest)
            if not isinstance(signature, str) or not verify_signature(
                self.approval_public_key, message, signature
            ):
                raise PermissionError("active checkpoint owner signature is invalid")
            return str(path)

    def list_versions(self):
        with self.lock:
            return [entry["version"] for entry in self._load()]

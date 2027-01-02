"""Ed25519 owner approvals. The private key must never be on the machine that runs the AI."""
import base64
import json
import os
import re
import stat
from pathlib import Path

from cryptography.exceptions import InvalidSignature, UnsupportedAlgorithm
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey


_MAX_KEY_BYTES = 64 * 1024


def _read_regular_key(path: Path, label: str, *, private: bool = False) -> bytes:
    """Read a bounded regular key file without following its final symlink."""
    path = Path(path)
    descriptor = None
    no_follow = getattr(os, "O_NOFOLLOW", 0)
    flags = os.O_RDONLY | getattr(os, "O_BINARY", 0)
    flags |= no_follow | getattr(os, "O_NONBLOCK", 0) | getattr(os, "O_CLOEXEC", 0)
    try:
        before = path.lstat()
        if stat.S_ISLNK(before.st_mode) or not stat.S_ISREG(before.st_mode):
            raise ValueError(f"{label} must be a regular non-symlink file")
        if before.st_size > _MAX_KEY_BYTES:
            raise ValueError(f"{label} exceeds the 64 KiB size limit")
        if private and os.name == "posix":
            if hasattr(os, "geteuid") and before.st_uid != os.geteuid():
                raise ValueError("private key must be owned by the current user")
            if stat.S_IMODE(before.st_mode) & 0o077:
                raise ValueError("private key permissions must be 0600 or stricter")
        descriptor = os.open(path, flags)
        opened = os.fstat(descriptor)
        if not stat.S_ISREG(opened.st_mode) or opened.st_size > _MAX_KEY_BYTES:
            raise ValueError(f"{label} changed to an unsafe or oversized file")
        # O_NOFOLLOW prevents a final-component symlink, but it does not prevent
        # replacement with another regular file between lstat() and open().
        # Pin the opened descriptor to the exact inode inspected above.
        if (before.st_dev, before.st_ino) != (opened.st_dev, opened.st_ino):
            raise ValueError(f"{label} changed during secure open")
        if private and os.name == "posix":
            if hasattr(os, "geteuid") and opened.st_uid != os.geteuid():
                raise ValueError("private key must be owned by the current user")
            if stat.S_IMODE(opened.st_mode) & 0o077:
                raise ValueError("private key permissions must be 0600 or stricter")
        after = path.lstat()
        if stat.S_ISLNK(after.st_mode) or (after.st_dev, after.st_ino) != (opened.st_dev, opened.st_ino):
            raise ValueError(f"{label} changed during secure open")
        with os.fdopen(descriptor, "rb", closefd=False) as stream:
            data = stream.read(_MAX_KEY_BYTES + 1)
        if len(data) > _MAX_KEY_BYTES:
            raise ValueError(f"{label} exceeds the 64 KiB size limit")
        return data
    except OSError as error:
        raise ValueError(f"{label} cannot be read safely") from error
    finally:
        if descriptor is not None:
            os.close(descriptor)


def approval_message(action: str, version: str, manifest_sha256: str, sequence: int | None = None) -> bytes:
    """Create a domain-separated approval bound to an action, version, and exact manifest."""
    if action not in {"activate", "rollback", "deactivate"}:
        raise ValueError("unsupported approval action")
    if not isinstance(version, str) or not version:
        raise ValueError("checkpoint version is required")
    if not isinstance(manifest_sha256, str) or not re.fullmatch(r"[a-f0-9]{64}", manifest_sha256):
        raise ValueError("a valid SHA-256 manifest digest is required")
    fields = {"action": action, "version": version, "manifest_sha256": manifest_sha256}
    if sequence is not None:
        if type(sequence) is not int or sequence < 1:
            raise ValueError("sequence must be a positive integer")
        fields["sequence"] = sequence
    payload = json.dumps(
        fields,
        sort_keys=True,
        separators=(",", ":"),
    ).encode("utf-8")
    return b"AutoMindAI owner approval v1\n" + payload


def generate_keys(private_path: Path, public_path: Path, password: bytes) -> None:
    if not password:
        raise ValueError("a password for the private key is required")
    if Path(private_path).resolve() == Path(public_path).resolve():
        raise ValueError("private and public key paths must be different")
    if Path(private_path).exists() or Path(public_path).exists():
        raise FileExistsError("refusing to overwrite an existing key")
    private_path = Path(private_path)
    public_path = Path(public_path)
    key = Ed25519PrivateKey.generate()
    private_bytes = key.private_bytes(
        serialization.Encoding.PEM,
        serialization.PrivateFormat.PKCS8,
        serialization.BestAvailableEncryption(password),
    )
    public_bytes = key.public_key().public_bytes(
        serialization.Encoding.PEM,
        serialization.PublicFormat.SubjectPublicKeyInfo,
    )
    created_private = False
    created_public = False
    try:
        private_fd = os.open(private_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        created_private = True
        with os.fdopen(private_fd, "wb") as stream:
            stream.write(private_bytes)
            stream.flush()
            os.fsync(stream.fileno())
        public_fd = os.open(public_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o644)
        created_public = True
        with os.fdopen(public_fd, "wb") as stream:
            stream.write(public_bytes)
            stream.flush()
            os.fsync(stream.fileno())
    except Exception:
        if created_private:
            private_path.unlink(missing_ok=True)
        if created_public:
            public_path.unlink(missing_ok=True)
        raise


def sign(private_path: Path, password: bytes, message: bytes) -> str:
    key = serialization.load_pem_private_key(_read_regular_key(private_path, "private key", private=True), password)
    if not isinstance(key, Ed25519PrivateKey):
        raise ValueError("an Ed25519 private key is required")
    return base64.b64encode(key.sign(message)).decode()


def verify_signature(public_path, message: bytes, signature: str) -> bool:
    """Fail closed: any missing, malformed, or unsupported key means not approved."""
    try:
        if not public_path:
            return False
        key = serialization.load_pem_public_key(_read_regular_key(public_path, "public key"))
        if not isinstance(key, Ed25519PublicKey):
            return False
        key.verify(base64.b64decode(signature, validate=True), message)
        return True
    except (InvalidSignature, OSError, ValueError, TypeError, UnsupportedAlgorithm):
        return False


def source_change_approval_message(
    repository: str,
    base_sha: str,
    head_sha: str,
    diff_sha256: str,
    files: list[str],
    action: str = "apply",
) -> bytes:
    """Bind an offline Ed25519 approval to one exact repository diff and operation."""
    if not isinstance(repository, str) or not re.fullmatch(
        r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repository
    ):
        raise ValueError("repository must be an owner/name identifier")
    if not isinstance(base_sha, str) or not re.fullmatch(r"(?:[a-f0-9]{40}|[a-f0-9]{64})", base_sha):
        raise ValueError("base_sha must be a full Git commit SHA")
    if not isinstance(head_sha, str) or not re.fullmatch(r"(?:[a-f0-9]{40}|[a-f0-9]{64})", head_sha):
        raise ValueError("head_sha must be a full Git commit SHA")
    if base_sha == head_sha:
        raise ValueError("base_sha and head_sha must identify different commits")
    if not isinstance(diff_sha256, str) or not re.fullmatch(r"[a-f0-9]{64}", diff_sha256):
        raise ValueError("diff_sha256 must be a lowercase SHA-256 digest")
    if not isinstance(action, str) or action not in {"apply", "merge"}:
        raise ValueError("unsupported source-change approval action")
    if not isinstance(files, list) or not files or len(files) > 1000:
        raise ValueError("files must contain between 1 and 1000 repository paths")
    canonical_files = []
    for path in files:
        if not isinstance(path, str) or not path or len(path) > 1024:
            raise ValueError("each changed file must be a non-empty repository-relative path")
        if path.startswith("/") or "\\" in path or any(ord(ch) < 0x20 for ch in path):
            raise ValueError("changed file path is not canonical")
        parts = path.split("/")
        if any(part in {"", ".", ".."} for part in parts):
            raise ValueError("changed file path contains an unsafe component")
        canonical_files.append(path)
    if len(set(canonical_files)) != len(canonical_files):
        raise ValueError("changed file list must not contain duplicates")
    payload = json.dumps(
        {
            "action": action,
            "base_sha": base_sha,
            "diff_sha256": diff_sha256,
            "files": sorted(canonical_files),
            "head_sha": head_sha,
            "repository": repository,
        },
        sort_keys=True,
        separators=(",", ":"),
    ).encode("utf-8")
    return b"AutoMindAI source change approval v1\n" + payload


def verify_source_change_approval(
    public_path,
    repository: str,
    base_sha: str,
    head_sha: str,
    diff_sha256: str,
    files: list[str],
    signature: str,
    action: str = "apply",
) -> bool:
    """Verify an exact-diff approval; malformed inputs and missing keys fail closed."""
    try:
        message = source_change_approval_message(
            repository, base_sha, head_sha, diff_sha256, files, action
        )
    except (TypeError, ValueError):
        return False
    return verify_signature(public_path, message, signature)

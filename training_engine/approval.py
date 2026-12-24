"""Ed25519 owner approvals. The private key must never be on the machine that runs the AI."""
import base64
import json
import os
import re
from pathlib import Path

from cryptography.exceptions import InvalidSignature, UnsupportedAlgorithm
from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey, Ed25519PublicKey


def approval_message(action: str, version: str, manifest_sha256: str) -> bytes:
    """Create a domain-separated approval bound to an action, version, and exact manifest."""
    if action not in {"activate", "rollback"}:
        raise ValueError("unsupported approval action")
    if not isinstance(version, str) or not version:
        raise ValueError("checkpoint version is required")
    if not isinstance(manifest_sha256, str) or not re.fullmatch(r"[a-f0-9]{64}", manifest_sha256):
        raise ValueError("a valid SHA-256 manifest digest is required")
    payload = json.dumps(
        {"action": action, "version": version, "manifest_sha256": manifest_sha256},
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
    key = serialization.load_pem_private_key(Path(private_path).read_bytes(), password)
    if not isinstance(key, Ed25519PrivateKey):
        raise ValueError("an Ed25519 private key is required")
    return base64.b64encode(key.sign(message)).decode()


def verify_signature(public_path, message: bytes, signature: str) -> bool:
    """Fail closed: any missing, malformed, or unsupported key means not approved."""
    try:
        if not public_path or Path(public_path).is_symlink():
            return False
        key = serialization.load_pem_public_key(Path(public_path).read_bytes())
        if not isinstance(key, Ed25519PublicKey):
            return False
        key.verify(base64.b64decode(signature, validate=True), message)
        return True
    except (InvalidSignature, OSError, ValueError, TypeError, UnsupportedAlgorithm):
        return False

"""Ed25519 owner approvals. The private key must never be on the machine that runs the AI."""
import base64
import json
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
    key = Ed25519PrivateKey.generate()
    Path(private_path).touch(mode=0o600)
    Path(private_path).write_bytes(key.private_bytes(
        serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
        serialization.BestAvailableEncryption(password)))
    Path(public_path).write_bytes(key.public_key().public_bytes(
        serialization.Encoding.PEM, serialization.PublicFormat.SubjectPublicKeyInfo))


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

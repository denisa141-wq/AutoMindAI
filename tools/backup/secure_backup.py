#!/usr/bin/env python3
"""Authenticated backup encryption and safe key rotation for AutoMindAI."""
from __future__ import annotations
import argparse
import getpass
import os
import struct
import tempfile
from pathlib import Path
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.pbkdf2 import PBKDF2HMAC

MAGIC = b"AMBAK01\0"
HEADER_LEN = 8 + 4 + 16 + 12
ITERATIONS = 600_000
KEY_BYTES = 32


def _derive(passphrase: str, salt: bytes, iterations: int) -> bytes:
    if not passphrase:
        raise ValueError("Passphrase must not be empty")
    return PBKDF2HMAC(algorithm=hashes.SHA256(), length=KEY_BYTES,
                      salt=salt, iterations=iterations).derive(passphrase.encode("utf-8"))


def encrypt_bytes(data: bytes, passphrase: str) -> bytes:
    salt, nonce = os.urandom(16), os.urandom(12)
    key = _derive(passphrase, salt, ITERATIONS)
    header = MAGIC + struct.pack(">I", ITERATIONS) + salt + nonce
    return header + AESGCM(key).encrypt(nonce, data, header)


def decrypt_bytes(blob: bytes, passphrase: str) -> bytes:
    if len(blob) < HEADER_LEN + 16 or blob[:8] != MAGIC:
        raise ValueError("Invalid or truncated AutoMindAI backup container")
    iterations = struct.unpack(">I", blob[8:12])[0]
    if not 100_000 <= iterations <= 5_000_000:
        raise ValueError("Unsafe or unsupported KDF iteration count")
    salt, nonce, header = blob[12:28], blob[28:40], blob[:HEADER_LEN]
    return AESGCM(_derive(passphrase, salt, iterations)).decrypt(nonce, blob[HEADER_LEN:], header)


def _atomic_write(path: Path, payload: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix=path.name + ".", suffix=".tmp", dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(payload)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temp_name, path)
    except Exception:
        try:
            os.unlink(temp_name)
        except OSError:
            pass
        raise


def encrypt_file(path: Path, passphrase: str) -> None:
    _atomic_write(path, encrypt_bytes(path.read_bytes(), passphrase))


def decrypt_file(path: Path, passphrase: str, output: Path) -> None:
    _atomic_write(output, decrypt_bytes(path.read_bytes(), passphrase))


def rotate_file(path: Path, old_passphrase: str, new_passphrase: str) -> None:
    clear = decrypt_bytes(path.read_bytes(), old_passphrase)
    replacement = encrypt_bytes(clear, new_passphrase)
    if decrypt_bytes(replacement, new_passphrase) != clear:
        raise RuntimeError("Post-encryption verification failed; original retained")
    _atomic_write(path, replacement)


def main() -> int:
    parser = argparse.ArgumentParser(description="AutoMindAI secure backup utility")
    sub = parser.add_subparsers(dest="command", required=True)
    for name in ("encrypt", "decrypt", "rotate"):
        p = sub.add_parser(name)
        p.add_argument("file", type=Path)
        if name == "decrypt":
            p.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        if args.command == "encrypt":
            encrypt_file(args.file, getpass.getpass("New backup passphrase: "))
        elif args.command == "decrypt":
            decrypt_file(args.file, getpass.getpass("Backup passphrase: "), args.output)
        else:
            old = getpass.getpass("Current backup passphrase: ")
            new = getpass.getpass("New backup passphrase: ")
            if old == new:
                raise ValueError("New passphrase must differ from current passphrase")
            rotate_file(args.file, old, new)
        print("OK")
        return 0
    except Exception as exc:
        print(f"ERROR: {exc}")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

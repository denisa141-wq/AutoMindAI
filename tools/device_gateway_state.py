#!/usr/bin/env python3
"""Transactional SQLite state for Device Gateway anti-replay and rate limits."""
from __future__ import annotations

import os
import sqlite3
import threading
import time
from pathlib import Path


# SQLite INTEGER and Android/Kotlin Long are signed 64-bit values.
MAX_SEQUENCE = (1 << 63) - 1
MAX_MESSAGES_PER_WINDOW = 120
RATE_WINDOW_SECONDS = 60


class SQLiteDeviceGatewayStateStore:
    """Single-host durable sequence, idempotency and rate-limit state.

    BEGIN IMMEDIATE serializes reservations across gateway processes sharing
    this local database. SQLite on network filesystems is not supported.
    """

    def __init__(self, path: str | os.PathLike[str]) -> None:
        raw = os.fspath(path).strip() if isinstance(path, (str, os.PathLike)) else ""
        if not raw or raw == ":memory:":
            raise ValueError("Device Gateway state database must be a persistent file path")
        candidate = Path(raw).expanduser()
        if not candidate.is_absolute():
            raise ValueError("Device Gateway state database path must be absolute")
        if candidate.is_symlink() or candidate.parent.is_symlink():
            raise ValueError("Device Gateway state database and directory must not be symlinks")
        candidate.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
        if os.name == "posix":
            parent_mode = candidate.parent.stat().st_mode & 0o777
            if parent_mode & 0o077:
                raise ValueError("Device Gateway state database directory must be private (mode 0700)")
        if candidate.exists() and not candidate.is_file():
            raise ValueError("Device Gateway state database path is not a regular file")

        self.path = candidate
        self._lock = threading.RLock()
        self._closed = False
        self._connection = sqlite3.connect(
            str(candidate),
            timeout=5.0,
            isolation_level=None,
            check_same_thread=False,
        )
        try:
            self._connection.execute("PRAGMA busy_timeout=5000")
            journal_mode = self._connection.execute("PRAGMA journal_mode=WAL").fetchone()
            if not journal_mode or str(journal_mode[0]).lower() != "wal":
                raise RuntimeError("Device Gateway state database requires SQLite WAL mode")
            self._connection.execute("PRAGMA synchronous=FULL")
            self._connection.execute("PRAGMA foreign_keys=ON")
            self._connection.execute("PRAGMA trusted_schema=OFF")
            version = int(self._connection.execute("PRAGMA user_version").fetchone()[0])
            if version > 1:
                raise RuntimeError("Device Gateway state database schema is newer than this server")
            self._connection.executescript(
                """
                CREATE TABLE IF NOT EXISTS device_gateway_sequence (
                    device_id TEXT PRIMARY KEY NOT NULL,
                    last_sequence INTEGER NOT NULL CHECK(last_sequence >= 0)
                );
                CREATE TABLE IF NOT EXISTS device_gateway_idempotency (
                    idempotency_key TEXT PRIMARY KEY NOT NULL,
                    device_id TEXT NOT NULL,
                    sequence INTEGER NOT NULL,
                    expires_at INTEGER NOT NULL
                );
                CREATE INDEX IF NOT EXISTS device_gateway_idempotency_expiry
                    ON device_gateway_idempotency(expires_at);
                CREATE TABLE IF NOT EXISTS device_gateway_rate (
                    device_id TEXT NOT NULL,
                    received_at INTEGER NOT NULL
                );
                CREATE INDEX IF NOT EXISTS device_gateway_rate_window
                    ON device_gateway_rate(device_id, received_at);
                PRAGMA user_version=1;
                """
            )
            if os.name == "posix":
                os.chmod(candidate, 0o600)
        except Exception:
            self._connection.close()
            self._closed = True
            raise

    def _ensure_open(self) -> None:
        if self._closed:
            raise RuntimeError("Device Gateway state database is closed")

    def next_sequence(self, device_id: str) -> int:
        with self._lock:
            self._ensure_open()
            row = self._connection.execute(
                "SELECT last_sequence FROM device_gateway_sequence WHERE device_id = ?",
                (device_id,),
            ).fetchone()
            if row is None:
                return 1
            # Saturate at the protocol limit instead of returning an integer
            # Android/Kotlin Long cannot represent after sequence exhaustion.
            return min(int(row[0]) + 1, MAX_SEQUENCE)

    def reserve_message(
        self,
        device_id: str,
        sequence: int,
        idempotency_key: str,
        *,
        expires_at_unix: int | None = None,
        now_unix: int | None = None,
    ) -> str:
        if (
            isinstance(sequence, bool)
            or not isinstance(sequence, int)
            or not 0 < sequence <= MAX_SEQUENCE
        ):
            raise ValueError("Device Gateway sequence must fit a positive signed 64-bit integer")
        if not isinstance(device_id, str) or not device_id:
            raise ValueError("Device Gateway device id is required")
        if not isinstance(idempotency_key, str) or not idempotency_key:
            raise ValueError("Device Gateway idempotency key is required")
        if now_unix is not None and (isinstance(now_unix, bool) or not isinstance(now_unix, int)):
            raise ValueError("Device Gateway clock value must be an integer")
        if expires_at_unix is not None and (
            isinstance(expires_at_unix, bool) or not isinstance(expires_at_unix, int)
        ):
            raise ValueError("Device Gateway expiry must be an integer")
        now = int(time.time()) if now_unix is None else now_unix
        dedup_expires = (
            expires_at_unix
            if expires_at_unix is not None
            else now + 24 * 60 * 60
        )
        if dedup_expires <= now:
            return "expired"
        with self._lock:
            self._ensure_open()
            connection = self._connection
            connection.execute("BEGIN IMMEDIATE")
            try:
                connection.execute(
                    "DELETE FROM device_gateway_idempotency WHERE expires_at <= ?",
                    (now,),
                )
                duplicate = connection.execute(
                    "SELECT device_id, sequence FROM device_gateway_idempotency WHERE idempotency_key = ?",
                    (idempotency_key,),
                ).fetchone()
                if duplicate:
                    same_operation = (
                        duplicate[0] == device_id and int(duplicate[1]) == sequence
                    )
                    connection.execute("COMMIT")
                    return "duplicate" if same_operation else "idempotency_conflict"

                row = connection.execute(
                    "SELECT last_sequence FROM device_gateway_sequence WHERE device_id = ?",
                    (device_id,),
                ).fetchone()
                expected = int(row[0]) + 1 if row else 1
                if sequence < expected:
                    connection.execute("COMMIT")
                    return "replay"
                if sequence > expected:
                    connection.execute("COMMIT")
                    return "sequence_gap"

                connection.execute(
                    "DELETE FROM device_gateway_rate WHERE received_at <= ?",
                    (now - RATE_WINDOW_SECONDS,),
                )
                count = connection.execute(
                    "SELECT COUNT(*) FROM device_gateway_rate WHERE device_id = ?",
                    (device_id,),
                ).fetchone()[0]
                if int(count) >= MAX_MESSAGES_PER_WINDOW:
                    connection.execute("COMMIT")
                    return "rate_limited"

                connection.execute(
                    """
                    INSERT INTO device_gateway_sequence(device_id, last_sequence)
                    VALUES (?, ?)
                    ON CONFLICT(device_id) DO UPDATE SET last_sequence=excluded.last_sequence
                    """,
                    (device_id, sequence),
                )
                connection.execute(
                    """
                    INSERT INTO device_gateway_idempotency(
                        idempotency_key, device_id, sequence, expires_at
                    ) VALUES (?, ?, ?, ?)
                    """,
                    (idempotency_key, device_id, sequence, dedup_expires),
                )
                connection.execute(
                    "INSERT INTO device_gateway_rate(device_id, received_at) VALUES (?, ?)",
                    (device_id, now),
                )
                connection.execute("COMMIT")
                return "new"
            except Exception:
                connection.execute("ROLLBACK")
                raise

    def close(self) -> None:
        with self._lock:
            if not self._closed:
                self._connection.close()
                self._closed = True

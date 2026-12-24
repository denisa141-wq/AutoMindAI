#!/usr/bin/env python3
"""Bounded v1 PCM audio-session assembler for AutoMindAI voice gateways.

Transport contract: JSON control frames + binary PCM16LE payload frames.
This module is deliberately transport-agnostic; the hosting WebSocket backend
must authenticate the connection before calling these methods.
"""
from __future__ import annotations

import json
import re
import tempfile
import wave
from pathlib import Path
from typing import Any

PROTOCOL_VERSION = 1
AUDIO_ENCODING = "pcm_s16le"
SAMPLE_RATE_HZ = 16_000
CHANNELS = 1
SAMPLE_WIDTH_BYTES = 2
MAX_CHUNK_BYTES = 256 * 1024
MAX_AUDIO_SECONDS = 30
MAX_AUDIO_BYTES = SAMPLE_RATE_HZ * CHANNELS * SAMPLE_WIDTH_BYTES * MAX_AUDIO_SECONDS
MAX_CONTROL_BYTES = 8 * 1024
_ID_RE = re.compile(r"^[A-Za-z0-9._:-]{1,64}$")


class AudioProtocolError(ValueError):
    """Invalid or out-of-order audio protocol input."""


def encode_control(message_type: str, *, session_id: str, request_id: str,
                   sequence: int | None = None) -> str:
    if message_type not in {"audio.start", "audio.end", "audio.cancel"}:
        raise AudioProtocolError("Unsupported audio control message")
    payload: dict[str, Any] = {
        "protocol": "automindai.audio", "version": PROTOCOL_VERSION,
        "type": message_type, "session_id": session_id,
        "request_id": request_id,
    }
    if message_type == "audio.start":
        payload.update({"encoding": AUDIO_ENCODING, "sample_rate_hz": SAMPLE_RATE_HZ,
                        "channels": CHANNELS})
    if message_type == "audio.end":
        if isinstance(sequence, bool) or not isinstance(sequence, int) or sequence < 0:
            raise AudioProtocolError("audio.end requires a non-negative last_sequence")
        payload["last_sequence"] = sequence
    return json.dumps(payload, ensure_ascii=False, separators=(",", ":"))


def decode_control(raw: str | bytes) -> dict[str, Any]:
    encoded = raw.encode("utf-8") if isinstance(raw, str) else raw
    if not isinstance(encoded, bytes) or len(encoded) > MAX_CONTROL_BYTES:
        raise AudioProtocolError("Control frame exceeds 8192 bytes")
    try:
        message = json.loads(encoded.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise AudioProtocolError("Control frame must be valid UTF-8 JSON") from exc
    if not isinstance(message, dict):
        raise AudioProtocolError("Control frame must be a JSON object")
    if message.get("protocol") != "automindai.audio" or message.get("version") != PROTOCOL_VERSION:
        raise AudioProtocolError("Unsupported audio protocol or version")
    if message.get("type") not in {"audio.start", "audio.end", "audio.cancel"}:
        raise AudioProtocolError("Unsupported audio control message")
    for key in ("session_id", "request_id"):
        value = message.get(key)
        if not isinstance(value, str) or not _ID_RE.fullmatch(value):
            raise AudioProtocolError(f"Invalid {key}")
    if message["type"] == "audio.start":
        if (message.get("encoding") != AUDIO_ENCODING or
                message.get("sample_rate_hz") != SAMPLE_RATE_HZ or
                message.get("channels") != CHANNELS):
            raise AudioProtocolError("Expected mono 16 kHz PCM16LE audio")
    if message["type"] == "audio.end":
        sequence = message.get("last_sequence")
        if isinstance(sequence, bool) or not isinstance(sequence, int) or sequence < 0:
            raise AudioProtocolError("audio.end requires a non-negative last_sequence")
    return message


class AudioSessionAssembler:
    """Assembles strictly ordered PCM chunks into a validated temporary WAV."""

    def __init__(self, session_id: str, output_dir: str | Path | None = None):
        if not isinstance(session_id, str) or not _ID_RE.fullmatch(session_id):
            raise AudioProtocolError("Invalid session_id")
        self.session_id = session_id
        self.output_dir = Path(output_dir) if output_dir is not None else Path(tempfile.gettempdir())
        self._request_id: str | None = None
        self._chunks: list[bytes] = []
        self._total_bytes = 0
        self._next_sequence = 0

    @property
    def active(self) -> bool:
        return self._request_id is not None

    def start(self, raw_control: str | bytes) -> None:
        message = decode_control(raw_control)
        if message["type"] != "audio.start" or message["session_id"] != self.session_id:
            raise AudioProtocolError("Expected audio.start for this session")
        if self.active:
            raise AudioProtocolError("An audio request is already active")
        self._request_id = message["request_id"]
        self._chunks = []
        self._total_bytes = 0
        self._next_sequence = 0

    def add_chunk(self, request_id: str, sequence: int, payload: bytes) -> None:
        if not self.active:
            raise AudioProtocolError("Audio chunk received without audio.start")
        if request_id != self._request_id:
            raise AudioProtocolError("Audio request_id mismatch")
        if isinstance(sequence, bool) or sequence != self._next_sequence:
            raise AudioProtocolError("Audio chunk sequence is not contiguous")
        if not isinstance(payload, bytes) or not 0 < len(payload) <= MAX_CHUNK_BYTES:
            raise AudioProtocolError("Audio chunk must contain 1..262144 bytes")
        if len(payload) % SAMPLE_WIDTH_BYTES:
            raise AudioProtocolError("PCM16LE chunk must have an even byte length")
        if self._total_bytes + len(payload) > MAX_AUDIO_BYTES:
            raise AudioProtocolError("Audio request exceeds 30 seconds")
        self._chunks.append(payload)
        self._total_bytes += len(payload)
        self._next_sequence += 1

    def finish(self, raw_control: str | bytes) -> Path:
        message = decode_control(raw_control)
        if not self.active or message["type"] != "audio.end":
            raise AudioProtocolError("Expected audio.end for an active request")
        if message["session_id"] != self.session_id or message["request_id"] != self._request_id:
            raise AudioProtocolError("Audio end session/request mismatch")
        if message["last_sequence"] != self._next_sequence - 1 or self._total_bytes == 0:
            raise AudioProtocolError("Audio end sequence mismatch or empty audio")
        self.output_dir.mkdir(parents=True, exist_ok=True)
        handle = tempfile.NamedTemporaryFile(prefix="automindai_audio_", suffix=".wav",
                                             dir=self.output_dir, delete=False)
        path = Path(handle.name)
        handle.close()
        try:
            with wave.open(str(path), "wb") as wav:
                wav.setnchannels(CHANNELS)
                wav.setsampwidth(SAMPLE_WIDTH_BYTES)
                wav.setframerate(SAMPLE_RATE_HZ)
                wav.writeframes(b"".join(self._chunks))
        except Exception:
            path.unlink(missing_ok=True)
            raise
        self.cancel()
        return path

    def cancel(self) -> None:
        self._request_id = None
        self._chunks = []
        self._total_bytes = 0
        self._next_sequence = 0

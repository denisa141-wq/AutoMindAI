#!/usr/bin/env python3
"""Bounded v1 PCM audio-session assembler for AutoMindAI voice gateways.

Transport contract: JSON control frames + binary PCM16LE payload frames.
The hosting WebSocket backend must authenticate the connection and bind the
session identifier to that authenticated principal before dispatching frames.
"""
from __future__ import annotations

import json
import re
import tempfile
import wave
from pathlib import Path
from typing import Any

PROTOCOL_NAME = "automindai.audio"
PROTOCOL_VERSION = 1
AUDIO_ENCODING = "pcm_s16le"
SAMPLE_RATE_HZ = 16_000
CHANNELS = 1
SAMPLE_WIDTH_BYTES = 2
MAX_CHUNK_BYTES = 256 * 1024
MAX_AUDIO_SECONDS = 30
MAX_AUDIO_BYTES = SAMPLE_RATE_HZ * CHANNELS * SAMPLE_WIDTH_BYTES * MAX_AUDIO_SECONDS
MAX_CONTROL_BYTES = 8 * 1024
_ID_RE = re.compile(r"[A-Za-z0-9._:-]{1,64}\Z", re.ASCII)
_CONTROL_TYPES = {"audio.start", "audio.end", "audio.cancel"}


class AudioProtocolError(ValueError):
    """Invalid or out-of-order audio protocol input."""


def _validate_id(value: object, field: str) -> str:
    if not isinstance(value, str) or _ID_RE.fullmatch(value) is None:
        raise AudioProtocolError(f"Invalid {field}")
    return value


def _reject_duplicate_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    result: dict[str, Any] = {}
    for key, value in pairs:
        if key in result:
            raise AudioProtocolError(f"Duplicate JSON field: {key}")
        result[key] = value
    return result


def _decode_json(raw: str | bytes) -> dict[str, Any]:
    if isinstance(raw, str):
        try:
            encoded = raw.encode("utf-8")
        except UnicodeEncodeError as exc:
            raise AudioProtocolError("Control frame must be valid UTF-8") from exc
    elif isinstance(raw, bytes):
        encoded = raw
    else:
        raise AudioProtocolError("Control frame must be UTF-8 text or bytes")
    if len(encoded) > MAX_CONTROL_BYTES:
        raise AudioProtocolError("Control frame exceeds 8192 bytes")
    try:
        message = json.loads(encoded.decode("utf-8"), object_pairs_hook=_reject_duplicate_keys)
    except AudioProtocolError:
        raise
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise AudioProtocolError("Control frame must be valid UTF-8 JSON") from exc
    if not isinstance(message, dict):
        raise AudioProtocolError("Control frame must be a JSON object")
    return message


def encode_control(message_type: str, *, session_id: str, request_id: str,
                   sequence: int | None = None) -> str:
    if message_type not in _CONTROL_TYPES:
        raise AudioProtocolError("Unsupported audio control message")
    session_id = _validate_id(session_id, "session_id")
    request_id = _validate_id(request_id, "request_id")
    payload: dict[str, Any] = {
        "protocol": PROTOCOL_NAME,
        "version": PROTOCOL_VERSION,
        "type": message_type,
        "session_id": session_id,
        "request_id": request_id,
    }
    if message_type == "audio.start":
        if sequence is not None:
            raise AudioProtocolError("audio.start does not accept a sequence")
        payload.update({
            "encoding": AUDIO_ENCODING,
            "sample_rate_hz": SAMPLE_RATE_HZ,
            "channels": CHANNELS,
        })
    elif message_type == "audio.end":
        if isinstance(sequence, bool) or not isinstance(sequence, int) or sequence < 0:
            raise AudioProtocolError("audio.end requires a non-negative last_sequence")
        payload["last_sequence"] = sequence
    elif sequence is not None:
        raise AudioProtocolError("audio.cancel does not accept a sequence")
    return json.dumps(payload, ensure_ascii=True, separators=(",", ":"))


def decode_control(raw: str | bytes) -> dict[str, Any]:
    message = _decode_json(raw)
    if message.get("protocol") != PROTOCOL_NAME:
        raise AudioProtocolError("Unsupported audio protocol")
    version = message.get("version")
    if isinstance(version, bool) or not isinstance(version, int) or version != PROTOCOL_VERSION:
        raise AudioProtocolError("Unsupported audio protocol version")
    message_type = message.get("type")
    if message_type not in _CONTROL_TYPES:
        raise AudioProtocolError("Unsupported audio control message")

    common = {"protocol", "version", "type", "session_id", "request_id"}
    expected = common
    if message_type == "audio.start":
        expected = common | {"encoding", "sample_rate_hz", "channels"}
    elif message_type == "audio.end":
        expected = common | {"last_sequence"}
    if set(message) != expected:
        raise AudioProtocolError("Audio control frame has missing or unknown fields")

    _validate_id(message.get("session_id"), "session_id")
    _validate_id(message.get("request_id"), "request_id")
    if message_type == "audio.start":
        if (message.get("encoding") != AUDIO_ENCODING or
                isinstance(message.get("sample_rate_hz"), bool) or
                message.get("sample_rate_hz") != SAMPLE_RATE_HZ or
                isinstance(message.get("channels"), bool) or
                message.get("channels") != CHANNELS):
            raise AudioProtocolError("Expected mono 16 kHz PCM16LE audio")
    elif message_type == "audio.end":
        sequence = message.get("last_sequence")
        if isinstance(sequence, bool) or not isinstance(sequence, int) or sequence < 0:
            raise AudioProtocolError("audio.end requires a non-negative last_sequence")
    return message


class AudioSessionAssembler:
    """Assembles strictly ordered PCM chunks into a validated temporary WAV."""

    def __init__(self, session_id: str, output_dir: str | Path | None = None):
        self.session_id = _validate_id(session_id, "session_id")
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
        if isinstance(sequence, bool) or not isinstance(sequence, int) or sequence != self._next_sequence:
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
        handle = tempfile.NamedTemporaryFile(
            prefix="automindai_audio_", suffix=".wav", dir=self.output_dir, delete=False
        )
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

    def cancel(self, raw_control: str | bytes | None = None) -> None:
        if raw_control is not None:
            message = decode_control(raw_control)
            if message["type"] != "audio.cancel" or not self.active:
                raise AudioProtocolError("Expected audio.cancel for an active request")
            if message["session_id"] != self.session_id or message["request_id"] != self._request_id:
                raise AudioProtocolError("Audio cancel session/request mismatch")
        self._request_id = None
        self._chunks = []
        self._total_bytes = 0
        self._next_sequence = 0

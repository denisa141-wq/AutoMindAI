#!/usr/bin/env python3
"""Authenticated Android PCM WebSocket gateway for AutoMindAI.

No built-in token format or development credential is provided. A deployment
must inject a verifier backed by the configured identity provider.
"""
from __future__ import annotations

import asyncio
import json
import math
import re
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path
from typing import TYPE_CHECKING, Protocol

if TYPE_CHECKING:
    from fastapi import FastAPI

try:
    from audio_session_protocol import AudioProtocolError, AudioSessionAssembler, decode_control
except ImportError:
    from tools.audio_session_protocol import AudioProtocolError, AudioSessionAssembler, decode_control


@dataclass(frozen=True)
class AudioPrincipal:
    account_id: str
    session_id: str
    expires_at: float

    def active(self, now: float | None = None) -> bool:
        return self.expires_at > (time.time() if now is None else now)


class BearerTokenVerifier(Protocol):
    async def verify(self, token: str) -> AudioPrincipal | None: ...


class Transcriber(Protocol):
    async def transcribe(self, wav_path: Path, request_id: str) -> dict: ...


class WhisperWorkerClient:
    """Single resident line-oriented worker; requests are serialized."""

    def __init__(self, command: list[str], env: dict[str, str] | None = None,
                 timeout_seconds: float = 45.0):
        if not command or timeout_seconds <= 0 or timeout_seconds > 120:
            raise ValueError("Invalid Whisper worker configuration")
        self.command = command
        self.env = env
        self.timeout_seconds = timeout_seconds
        self.process: asyncio.subprocess.Process | None = None
        self._lock = asyncio.Lock()

    async def start(self) -> None:
        if self.process and self.process.returncode is None:
            return
        self.process = await asyncio.create_subprocess_exec(
            *self.command, stdin=asyncio.subprocess.PIPE,
            stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.DEVNULL,
            env=self.env,
        )
        assert self.process.stdout is not None
        try:
            raw = await asyncio.wait_for(self.process.stdout.readline(), self.timeout_seconds)
            ready = json.loads(raw.decode("utf-8"))
        except Exception:
            await self.close()
            raise RuntimeError("Whisper worker did not become ready")
        if ready != {"ok": True, "ready": True}:
            await self.close()
            raise RuntimeError("Whisper worker initialization failed")

    async def transcribe(self, wav_path: Path, request_id: str) -> dict:
        async with self._lock:
            await self.start()
            assert self.process and self.process.stdin and self.process.stdout
            payload = json.dumps({"command": "transcribe", "request_id": request_id,
                                  "wav_path": str(wav_path)}, separators=(",", ":")).encode() + b"\n"
            if len(payload) > 8192:
                raise RuntimeError("Whisper worker request exceeds protocol limit")
            self.process.stdin.write(payload)
            await self.process.stdin.drain()
            try:
                raw = await asyncio.wait_for(self.process.stdout.readline(), self.timeout_seconds)
            except asyncio.TimeoutError:
                await self.close()
                raise RuntimeError("Whisper worker timed out")
            if not raw or len(raw) > 20_000:
                await self.close()
                raise RuntimeError("Whisper worker returned an invalid response")
            try:
                response = json.loads(raw.decode("utf-8"))
            except (UnicodeDecodeError, json.JSONDecodeError):
                await self.close()
                raise RuntimeError("Whisper worker returned malformed JSON")
            if not isinstance(response, dict) or response.get("request_id") != request_id:
                await self.close()
                raise RuntimeError("Whisper worker response correlation failed")
            if response.get("ok") is not True:
                raise RuntimeError("Whisper transcription failed")
            text = response.get("text")
            if not isinstance(text, str) or len(text.encode("utf-8")) > 16_384:
                await self.close()
                raise RuntimeError("Whisper worker returned invalid transcript")
            return {"text": text, "language": response.get("language", "ru"),
                    "language_probability": response.get("language_probability", 0.0)}

    async def close(self) -> None:
        process, self.process = self.process, None
        if process is None:
            return
        if process.returncode is None:
            process.terminate()
            try:
                await asyncio.wait_for(process.wait(), 3)
            except asyncio.TimeoutError:
                process.kill()
                await process.wait()


_TOKEN_RE = re.compile(r"[A-Za-z0-9._~+/-]{20,8188}={0,4}\Z", re.ASCII)
_SESSION_RE = re.compile(r"[A-Za-z0-9._:-]{1,64}\Z", re.ASCII)
_UUID_RE = re.compile(
    r"[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[1-8][0-9a-fA-F]{3}-[89abAB][0-9a-fA-F]{3}-[0-9a-fA-F]{12}\Z",
    re.ASCII,
)


async def _principal_still_valid(verifier: BearerTokenVerifier, token: str,
                                 principal: AudioPrincipal) -> bool:
    try:
        refreshed = await asyncio.wait_for(verifier.verify(token), timeout=5.0)
    except Exception:
        return False
    return (isinstance(refreshed, AudioPrincipal) and refreshed.active() and
            refreshed.account_id == principal.account_id and
            refreshed.session_id == principal.session_id)


def _validated_transcript(result: dict) -> dict:
    if not isinstance(result, dict):
        raise RuntimeError("Whisper transcriber returned an invalid response")
    text = result.get("text")
    language = result.get("language")
    probability = result.get("language_probability")
    if not isinstance(text, str) or len(text.encode("utf-8")) > 16_384:
        raise RuntimeError("Whisper transcriber returned invalid text")
    if not isinstance(language, str) or not re.fullmatch(r"[A-Za-z-]{2,16}", language):
        raise RuntimeError("Whisper transcriber returned invalid language metadata")
    if (isinstance(probability, bool) or not isinstance(probability, (int, float)) or
            not math.isfinite(probability) or not 0.0 <= probability <= 1.0):
        raise RuntimeError("Whisper transcriber returned invalid confidence metadata")
    return {"text": text, "language": language, "language_probability": float(probability)}


def _bearer(headers) -> str | None:
    raw = headers.get("authorization")
    if not raw or not raw.startswith("Bearer "):
        return None
    token = raw[7:]
    return token if _TOKEN_RE.fullmatch(token) else None


class ConnectionLimiter:
    """Atomic fail-fast connection admission; excess sockets are never queued."""
    def __init__(self, limit: int):
        if not 1 <= limit <= 32:
            raise ValueError("connection limit must be between 1 and 32")
        self._limit = limit
        self._active = 0
        self._lock = asyncio.Lock()

    async def try_acquire(self) -> bool:
        async with self._lock:
            if self._active >= self._limit:
                return False
            self._active += 1
            return True

    async def release(self) -> None:
        async with self._lock:
            if self._active <= 0:
                raise RuntimeError("connection limiter release without acquisition")
            self._active -= 1


async def handle_audio_socket(websocket, verifier: BearerTokenVerifier | None,
                              transcriber: Transcriber | None, output_dir: Path,
                              max_connections: ConnectionLimiter) -> None:
    # Authenticate before accepting or reading any audio data.
    token = _bearer(websocket.headers)
    if verifier is None or transcriber is None or token is None:
        await websocket.close(code=1008, reason="authentication or voice service unavailable")
        return
    try:
        principal = await asyncio.wait_for(verifier.verify(token), timeout=5.0)
    except Exception:
        principal = None
    if (not isinstance(principal, AudioPrincipal) or
            not isinstance(principal.account_id, str) or
            not _UUID_RE.fullmatch(principal.account_id) or
            not isinstance(principal.session_id, str) or
            not _SESSION_RE.fullmatch(principal.session_id) or
            not isinstance(principal.expires_at, (int, float)) or
            not math.isfinite(principal.expires_at) or not principal.active()):
        await websocket.close(code=1008, reason="authentication failed")
        return

    if not await max_connections.try_acquire():
        await websocket.close(code=1013, reason="voice capacity reached")
        return
    assembler: AudioSessionAssembler | None = None
    request_id: str | None = None
    sequence = 0
    try:
        await websocket.accept()
        while True:
            timeout = 35.0 if assembler is not None and assembler.active else 60.0
            message = await asyncio.wait_for(websocket.receive(), timeout=timeout)
            if message["type"] == "websocket.disconnect":
                break
            if not principal.active():
                raise AudioProtocolError("Authentication expired during audio session")
            if message.get("text") is not None:
                raw = message["text"]
                control = decode_control(raw)
                if control["session_id"] != principal.session_id:
                    raise AudioProtocolError("Session does not belong to authenticated principal")
                if control["type"] == "audio.start":
                    if assembler is not None and assembler.active:
                        raise AudioProtocolError("Audio request already active")
                    request_id = control["request_id"]
                    assembler = AudioSessionAssembler(principal.session_id, output_dir)
                    assembler.start(raw)
                    sequence = 0
                    await websocket.send_json({"type": "audio.accepted", "request_id": request_id})
                elif control["type"] == "audio.cancel":
                    if assembler is None:
                        raise AudioProtocolError("No active audio request")
                    assembler.cancel(raw)
                    request_id = None
                    await websocket.send_json({"type": "audio.cancelled"})
                elif control["type"] == "audio.end":
                    if assembler is None:
                        raise AudioProtocolError("No active audio request")
                    wav_path = assembler.finish(raw)
                    completed_id = request_id
                    request_id = None
                    try:
                        result = await asyncio.wait_for(
                            transcriber.transcribe(wav_path, completed_id), timeout=50.0
                        )
                    finally:
                        wav_path.unlink(missing_ok=True)
                    if not await _principal_still_valid(verifier, token, principal):
                        raise AudioProtocolError("Authentication expired or revoked during transcription")
                    result = _validated_transcript(result)
                    await websocket.send_json({"type": "audio.transcript", "request_id": completed_id,
                                               "text": result["text"], "language": result["language"],
                                               "language_probability": result["language_probability"]})
            elif message.get("bytes") is not None:
                if assembler is None or not assembler.active or request_id is None:
                    raise AudioProtocolError("Binary audio received without audio.start")
                assembler.add_chunk(request_id, sequence, message["bytes"])
                sequence += 1
            else:
                raise AudioProtocolError("Unsupported WebSocket frame")
    except (AudioProtocolError, ValueError, asyncio.TimeoutError):
        try:
            await websocket.close(code=1008, reason="invalid audio protocol")
        except Exception:
            pass
    except Exception as exc:
        if exc.__class__.__name__ != "WebSocketDisconnect":
            try:
                await websocket.close(code=1011, reason="voice processing failed")
            except Exception:
                pass
    finally:
        if assembler is not None:
            assembler.cancel()
        await max_connections.release()


def create_app(verifier: BearerTokenVerifier | None = None,
               transcriber: Transcriber | None = None,
               output_dir: str | Path | None = None,
               max_connections: int = 4) -> FastAPI:
    if not 1 <= max_connections <= 32:
        raise ValueError("max_connections must be between 1 and 32")
    destination = Path(output_dir).expanduser() if output_dir else Path(tempfile.gettempdir()) / "automindai-audio"
    if destination.is_symlink():
        raise ValueError("Audio temporary directory must not be a symlink")
    destination.mkdir(parents=True, exist_ok=True, mode=0o700)
    if destination.is_symlink() or not destination.is_dir():
        raise ValueError("Audio temporary path must be a regular directory")
    capacity = ConnectionLimiter(max_connections)
    try:
        from fastapi import FastAPI, WebSocket
    except ImportError as exc:
        raise RuntimeError("FastAPI is required to construct the Android audio ASGI app") from exc

    from contextlib import asynccontextmanager

    @asynccontextmanager
    async def lifespan(_app):
        if verifier is not None and transcriber is not None and hasattr(transcriber, "start"):
            await transcriber.start()
        try:
            yield
        finally:
            if transcriber is not None and hasattr(transcriber, "close"):
                await transcriber.close()

    app = FastAPI(title="AutoMindAI Android Audio Gateway", docs_url=None, redoc_url=None, lifespan=lifespan)

    @app.get("/health")
    async def health():
        return {"ok": True, "authenticated_audio_configured": verifier is not None and transcriber is not None}

    async def android_audio(websocket):
        await handle_audio_socket(websocket, verifier, transcriber, destination, capacity)

    # FastAPI resolves endpoint annotations from module globals. Set the concrete
    # WebSocket type after definition while keeping the framework import lazy.
    android_audio.__annotations__["websocket"] = WebSocket
    app.websocket("/v1/android/audio")(android_audio)
    return app

import asyncio
import importlib.util
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("android_audio_gateway", ROOT / "tools" / "android_audio_gateway.py")
GATEWAY = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = GATEWAY
SPEC.loader.exec_module(GATEWAY)


class FakeVerifier:
    def __init__(self, principal): self.principal = principal
    async def verify(self, token): return self.principal if token == "a" * 32 else None


class FakeSocket:
    def __init__(self, headers, messages):
        self.headers = headers
        self.messages = iter(messages)
        self.accepted = False
        self.closed = None
        self.sent = []
    async def accept(self): self.accepted = True
    async def receive(self):
        try: return next(self.messages)
        except StopIteration: return {"type": "websocket.disconnect"}
    async def send_json(self, payload): self.sent.append(payload)
    async def close(self, code=1000, reason=None): self.closed = (code, reason)


class FakeTranscriber:
    async def transcribe(self, wav_path, request_id):
        self.seen = (wav_path, request_id, wav_path.exists())
        return {"text": "проверка", "language": "ru", "language_probability": 0.99}


class GatewayTests(unittest.IsolatedAsyncioTestCase):
    def principal(self, session="session-1"):
        return GATEWAY.AudioPrincipal("12345678-1234-4234-8234-123456789abc", session, 4_000_000_000)

    async def test_missing_verifier_fails_closed_before_accept(self):
        socket = FakeSocket({"authorization": "Bearer " + "a" * 32}, [])
        await GATEWAY.handle_audio_socket(socket, None, FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
        self.assertFalse(socket.accepted)
        self.assertEqual(socket.closed[0], 1008)

    async def test_bad_token_fails_closed(self):
        socket = FakeSocket({"authorization": "Bearer " + "b" * 32}, [])
        await GATEWAY.handle_audio_socket(socket, FakeVerifier(self.principal()), FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
        self.assertFalse(socket.accepted)
        self.assertEqual(socket.closed[0], 1008)

    async def test_session_must_match_authenticated_claim(self):
        start = json.dumps({"protocol":"automindai.audio","version":1,"type":"audio.start","session_id":"attacker-session","request_id":"r1","encoding":"pcm_s16le","sample_rate_hz":16000,"channels":1})
        socket = FakeSocket({"authorization":"Bearer " + "a"*32}, [{"type":"websocket.receive","text":start}])
        await GATEWAY.handle_audio_socket(socket, FakeVerifier(self.principal()), FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
        self.assertEqual(socket.closed[0], 1008)
        self.assertEqual(socket.sent, [])

    async def test_audio_transcribes_and_temp_wav_is_removed(self):
        start = json.dumps({"protocol":"automindai.audio","version":1,"type":"audio.start","session_id":"session-1","request_id":"r1","encoding":"pcm_s16le","sample_rate_hz":16000,"channels":1})
        end = json.dumps({"protocol":"automindai.audio","version":1,"type":"audio.end","session_id":"session-1","request_id":"r1","last_sequence":0})
        transcriber = FakeTranscriber()
        with tempfile.TemporaryDirectory() as temp:
            socket = FakeSocket({"authorization":"Bearer " + "a"*32}, [
                {"type":"websocket.receive","text":start},
                {"type":"websocket.receive","bytes":b"\0\0"*800},
                {"type":"websocket.receive","text":end},
            ])
            await GATEWAY.handle_audio_socket(socket, FakeVerifier(self.principal()), transcriber, Path(temp), asyncio.Semaphore(2))
            self.assertTrue(transcriber.seen[2])
            self.assertFalse(transcriber.seen[0].exists())
            self.assertEqual(socket.sent[-1]["type"], "audio.transcript")
            self.assertEqual(socket.sent[-1]["text"], "проверка")
            self.assertEqual(list(Path(temp).iterdir()), [])

    async def test_invalid_transcriber_metadata_closes_connection_and_removes_wav(self):
        class InvalidTranscriber:
            async def transcribe(self, wav_path, request_id):
                self.path = wav_path
                return {"text": "bad", "language": "ru", "language_probability": float("nan")}
        start = json.dumps({"protocol":"automindai.audio","version":1,"type":"audio.start","session_id":"session-1","request_id":"r2","encoding":"pcm_s16le","sample_rate_hz":16000,"channels":1})
        end = json.dumps({"protocol":"automindai.audio","version":1,"type":"audio.end","session_id":"session-1","request_id":"r2","last_sequence":0})
        transcriber = InvalidTranscriber()
        with tempfile.TemporaryDirectory() as temp:
            socket = FakeSocket({"authorization":"Bearer " + "a"*32}, [
                {"type":"websocket.receive","text":start},
                {"type":"websocket.receive","bytes":b"\\0\\0"*800},
                {"type":"websocket.receive","text":end},
            ])
            await GATEWAY.handle_audio_socket(socket, FakeVerifier(self.principal()), transcriber, Path(temp), asyncio.Semaphore(2))
            self.assertEqual(socket.closed[0], 1011)
            self.assertFalse(transcriber.path.exists())
            self.assertEqual(list(Path(temp).iterdir()), [])

    async def test_expired_principal_is_rejected(self):
        expired = GATEWAY.AudioPrincipal("12345678-1234-4234-8234-123456789abc", "session-1", 1)
        socket = FakeSocket({"authorization": "Bearer " + "a" * 32}, [])
        await GATEWAY.handle_audio_socket(socket, FakeVerifier(expired), FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
        self.assertFalse(socket.accepted)
        self.assertEqual(socket.closed[0], 1008)

    async def test_invalid_authenticated_session_claim_is_rejected(self):
        invalid = GATEWAY.AudioPrincipal("12345678-1234-4234-8234-123456789abc", "bad/session", 4_000_000_000)
        socket = FakeSocket({"authorization": "Bearer " + "a" * 32}, [])
        await GATEWAY.handle_audio_socket(socket, FakeVerifier(invalid), FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
        self.assertFalse(socket.accepted)
        self.assertEqual(socket.closed[0], 1008)

    async def test_non_finite_expiry_is_rejected(self):
        invalid = GATEWAY.AudioPrincipal("12345678-1234-4234-8234-123456789abc", "session-1", float("inf"))
        socket = FakeSocket({"authorization": "Bearer " + "a" * 32}, [])
        await GATEWAY.handle_audio_socket(socket, FakeVerifier(invalid), FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
        self.assertFalse(socket.accepted)
        self.assertEqual(socket.closed[0], 1008)

    async def test_session_expiry_is_checked_before_each_audio_frame(self):
        import time
        principal = GATEWAY.AudioPrincipal("12345678-1234-4234-8234-123456789abc", "session-1", time.time() + 0.02)
        class ExpiringVerifier:
            async def verify(self, token): return principal
        class ExpiringSocket(FakeSocket):
            async def receive(self):
                item = await super().receive()
                if item.get("bytes") is not None:
                    await asyncio.sleep(0.03)
                return item
        start = json.dumps({"protocol":"automindai.audio","version":1,"type":"audio.start","session_id":"session-1","request_id":"r3","encoding":"pcm_s16le","sample_rate_hz":16000,"channels":1})
        socket = ExpiringSocket({"authorization":"Bearer " + "a"*32}, [
            {"type":"websocket.receive","text":start},
            {"type":"websocket.receive","bytes":b"\\0\\0"*800},
        ])
        await GATEWAY.handle_audio_socket(socket, ExpiringVerifier(), FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
        self.assertEqual(socket.closed[0], 1008)

    async def test_invalid_authorization_header_is_rejected(self):
        for header in ("", "Basic abc", "Bearer short", "Bearer " + "x"*9000, "Bearer " + "a"*32 + " "):
            socket = FakeSocket({"authorization": header}, [])
            await GATEWAY.handle_audio_socket(socket, FakeVerifier(self.principal()), FakeTranscriber(), Path(tempfile.gettempdir()), asyncio.Semaphore(2))
            self.assertFalse(socket.accepted)


if __name__ == "__main__": unittest.main()

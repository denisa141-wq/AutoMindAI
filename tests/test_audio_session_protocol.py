"""Protocol and bounded PCM assembly tests; no model/runtime required."""
from __future__ import annotations

import importlib.util
import json
import tempfile
import unittest
import wave
from pathlib import Path

MODULE_PATH = Path(__file__).resolve().parents[1] / "tools" / "audio_session_protocol.py"
SPEC = importlib.util.spec_from_file_location("audio_session_protocol", MODULE_PATH)
assert SPEC and SPEC.loader
PROTOCOL = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PROTOCOL)


def control(message_type="audio.start", **overrides):
    payload = {
        "protocol": PROTOCOL.PROTOCOL_NAME,
        "version": PROTOCOL.PROTOCOL_VERSION,
        "type": message_type,
        "session_id": "session-1",
        "request_id": "req-1",
    }
    if message_type == "audio.start":
        payload.update(encoding="pcm_s16le", sample_rate_hz=16000, channels=1)
    elif message_type == "audio.end":
        payload["last_sequence"] = 0
    payload.update(overrides)
    return json.dumps(payload, separators=(",", ":"))


class AudioSessionProtocolTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.assembler = PROTOCOL.AudioSessionAssembler("session-1", self.temp.name)

    def test_round_trip_builds_whisper_compatible_wav(self):
        self.assembler.start(control())
        self.assembler.add_chunk("req-1", 0, b"\x00\x00" * 8000)
        output = self.assembler.finish(control("audio.end", last_sequence=0))
        self.addCleanup(output.unlink, missing_ok=True)
        with wave.open(str(output), "rb") as wav:
            self.assertEqual((wav.getnchannels(), wav.getsampwidth(), wav.getframerate()), (1, 2, 16000))
            self.assertEqual(wav.getnframes(), 8000)
        self.assertFalse(self.assembler.active)

    def test_encode_control_round_trip(self):
        start = PROTOCOL.encode_control("audio.start", session_id="session-1", request_id="req-1")
        self.assertEqual(PROTOCOL.decode_control(start)["encoding"], "pcm_s16le")
        end = PROTOCOL.encode_control("audio.end", session_id="session-1", request_id="req-1", sequence=0)
        self.assertEqual(PROTOCOL.decode_control(end)["last_sequence"], 0)
        cancel = PROTOCOL.encode_control("audio.cancel", session_id="session-1", request_id="req-1")
        self.assertEqual(PROTOCOL.decode_control(cancel)["type"], "audio.cancel")

    def test_rejects_audio_before_start(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", 0, b"\0\0")

    def test_rejects_wrong_session(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.start(control(session_id="other"))

    def test_rejects_non_contiguous_sequence(self):
        self.assembler.start(control())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "sequence"):
            self.assembler.add_chunk("req-1", 1, b"\0\0")

    def test_rejects_boolean_sequence(self):
        self.assembler.start(control())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", True, b"\0\0")

    def test_rejects_request_id_mismatch(self):
        self.assembler.start(control())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "request_id"):
            self.assembler.add_chunk("other", 0, b"\0\0")

    def test_rejects_odd_pcm_byte_count(self):
        self.assembler.start(control())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "even"):
            self.assembler.add_chunk("req-1", 0, b"\0")

    def test_rejects_empty_chunk(self):
        self.assembler.start(control())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", 0, b"")

    def test_rejects_oversized_chunk(self):
        self.assembler.start(control())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", 0, b"\0" * (PROTOCOL.MAX_CHUNK_BYTES + 2))

    def test_rejects_end_sequence_mismatch(self):
        self.assembler.start(control())
        self.assembler.add_chunk("req-1", 0, b"\0\0")
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "sequence"):
            self.assembler.finish(control("audio.end", last_sequence=1))

    def test_rejects_empty_audio_end(self):
        self.assembler.start(control())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.finish(control("audio.end", last_sequence=-1))

    def test_rejects_wrong_audio_format(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.start(control(sample_rate_hz=48000))

    def test_rejects_boolean_version_and_format_fields(self):
        for overrides in ({"version": True}, {"channels": True}, {"sample_rate_hz": True}):
            with self.subTest(overrides=overrides), self.assertRaises(PROTOCOL.AudioProtocolError):
                PROTOCOL.decode_control(control(**overrides))

    def test_rejects_duplicate_json_fields(self):
        raw = control().replace('"version":1', '"version":1,"version":1')
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "Duplicate"):
            PROTOCOL.decode_control(raw)

    def test_rejects_unknown_fields(self):
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "unknown fields"):
            PROTOCOL.decode_control(control(untrusted_extra="value"))

    def test_rejects_invalid_identifiers(self):
        for field, value in (("session_id", "bad/id"), ("request_id", ""), ("session_id", "я")):
            with self.subTest(field=field), self.assertRaises(PROTOCOL.AudioProtocolError):
                PROTOCOL.decode_control(control(**{field: value}))

    def test_rejects_control_frame_over_limit_and_non_text(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            PROTOCOL.decode_control(b" " * (PROTOCOL.MAX_CONTROL_BYTES + 1))
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            PROTOCOL.decode_control(123)  # type: ignore[arg-type]

    def test_rejects_duplicate_start(self):
        self.assembler.start(control())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "already active"):
            self.assembler.start(control(request_id="req-2"))

    def test_cancel_requires_matching_session_and_request(self):
        self.assembler.start(control())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.cancel(control("audio.cancel", request_id="other"))
        self.assembler.cancel(control("audio.cancel"))
        self.assertFalse(self.assembler.active)

    def test_rejects_audio_over_thirty_seconds(self):
        self.assembler.start(control())
        chunk = b"\0" * PROTOCOL.MAX_CHUNK_BYTES
        count, remainder = divmod(PROTOCOL.MAX_AUDIO_BYTES, len(chunk))
        sequence = 0
        for _ in range(count):
            self.assembler.add_chunk("req-1", sequence, chunk)
            sequence += 1
        if remainder:
            self.assembler.add_chunk("req-1", sequence, b"\0" * remainder)
            sequence += 1
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "30 seconds"):
            self.assembler.add_chunk("req-1", sequence, b"\0\0")

    def test_encode_control_rejects_invalid_identifiers_and_unused_sequence(self):
        for kwargs in (
            {"session_id": "bad/id", "request_id": "req-1"},
            {"session_id": "session-1", "request_id": "bad/id"},
        ):
            with self.subTest(kwargs=kwargs), self.assertRaises(PROTOCOL.AudioProtocolError):
                PROTOCOL.encode_control("audio.start", **kwargs)
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            PROTOCOL.encode_control("audio.start", session_id="session-1",
                                    request_id="req-1", sequence=0)
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            PROTOCOL.encode_control("audio.cancel", session_id="session-1",
                                    request_id="req-1", sequence=0)

    def test_rejects_missing_control_fields(self):
        raw = control().replace(',"channels":1', '')
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "missing or unknown"):
            PROTOCOL.decode_control(raw)

    def test_cancel_rejects_wrong_session_and_wrong_type(self):
        self.assembler.start(control())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.cancel(control("audio.cancel", session_id="other"))
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.cancel(control("audio.end"))
        self.assertTrue(self.assembler.active)


if __name__ == "__main__":
    unittest.main()

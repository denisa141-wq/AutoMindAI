"""Protocol and bounded PCM assembly tests; no model/runtime required."""
from __future__ import annotations

import importlib.util
import tempfile
import unittest
import wave
from pathlib import Path

MODULE_PATH = Path(__file__).resolve().parents[1] / "tools" / "audio_session_protocol.py"
SPEC = importlib.util.spec_from_file_location("audio_session_protocol", MODULE_PATH)
assert SPEC and SPEC.loader
PROTOCOL = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PROTOCOL)


def start_message(request_id="req-1"):
    return ('{"protocol":"automindai.audio","version":1,"type":"audio.start",'
            f'"session_id":"session-1","request_id":"{request_id}",'
            '"encoding":"pcm_s16le","sample_rate_hz":16000,"channels":1}')


def end_message(last_sequence, request_id="req-1"):
    return ('{"protocol":"automindai.audio","version":1,"type":"audio.end",'
            f'"session_id":"session-1","request_id":"{request_id}",'
            f'"last_sequence":{last_sequence}' + '}')


class AudioSessionProtocolTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.assembler = PROTOCOL.AudioSessionAssembler("session-1", self.temp.name)

    def test_round_trip_builds_whisper_compatible_wav(self):
        self.assembler.start(start_message())
        self.assembler.add_chunk("req-1", 0, b"\x00\x00" * 8000)
        output = self.assembler.finish(end_message(0))
        self.addCleanup(output.unlink, missing_ok=True)
        PROTOCOL.decode_control(start_message())
        with wave.open(str(output), "rb") as wav:
            self.assertEqual((wav.getnchannels(), wav.getsampwidth(), wav.getframerate()), (1, 2, 16000))
            self.assertEqual(wav.getnframes(), 8000)
        self.assertFalse(self.assembler.active)

    def test_rejects_audio_before_start(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", 0, b"\0\0")

    def test_rejects_wrong_session(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.start(start_message().replace("session-1", "other"))

    def test_rejects_non_contiguous_sequence(self):
        self.assembler.start(start_message())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "sequence"):
            self.assembler.add_chunk("req-1", 1, b"\0\0")

    def test_rejects_request_id_mismatch(self):
        self.assembler.start(start_message())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "request_id"):
            self.assembler.add_chunk("other", 0, b"\0\0")

    def test_rejects_odd_pcm_byte_count(self):
        self.assembler.start(start_message())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "even"):
            self.assembler.add_chunk("req-1", 0, b"\0")

    def test_rejects_empty_chunk(self):
        self.assembler.start(start_message())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", 0, b"")

    def test_rejects_oversized_chunk(self):
        self.assembler.start(start_message())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", 0, b"\0" * (PROTOCOL.MAX_CHUNK_BYTES + 2))

    def test_rejects_end_sequence_mismatch(self):
        self.assembler.start(start_message())
        self.assembler.add_chunk("req-1", 0, b"\0\0")
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "sequence"):
            self.assembler.finish(end_message(1))

    def test_rejects_empty_audio_end(self):
        self.assembler.start(start_message())
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.finish(end_message(-1))

    def test_rejects_wrong_audio_format(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.start(start_message().replace("16000", "48000"))

    def test_rejects_unsupported_protocol_version(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            PROTOCOL.decode_control(start_message().replace('"version":1', '"version":2'))

    def test_rejects_control_frame_over_limit(self):
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            PROTOCOL.decode_control(b" " * (PROTOCOL.MAX_CONTROL_BYTES + 1))

    def test_rejects_duplicate_start(self):
        self.assembler.start(start_message())
        with self.assertRaisesRegex(PROTOCOL.AudioProtocolError, "already active"):
            self.assembler.start(start_message("req-2"))

    def test_encode_control_emits_valid_start_and_end_frames(self):
        start = PROTOCOL.encode_control("audio.start", session_id="session-1", request_id="req-1")
        self.assertEqual(PROTOCOL.decode_control(start)["encoding"], "pcm_s16le")
        end = PROTOCOL.encode_control("audio.end", session_id="session-1", request_id="req-1", sequence=0)
        self.assertEqual(PROTOCOL.decode_control(end)["last_sequence"], 0)

    def test_rejects_audio_over_thirty_seconds(self):
        self.assembler.start(start_message())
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

    def test_cancel_clears_session(self):
        self.assembler.start(start_message())
        self.assembler.add_chunk("req-1", 0, b"\0\0")
        self.assembler.cancel()
        self.assertFalse(self.assembler.active)
        with self.assertRaises(PROTOCOL.AudioProtocolError):
            self.assembler.add_chunk("req-1", 1, b"\0\0")


if __name__ == "__main__":
    unittest.main()

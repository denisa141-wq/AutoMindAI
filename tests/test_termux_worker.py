import io
import unittest

from tools.termux_agent.worker import _read_utf8_chunk


class ReportChunkTests(unittest.TestCase):
    def test_chunk_ends_on_utf8_boundary_and_offsets_are_exact(self):
        payload = "Aя🙂Z".encode("utf-8")
        stream = io.BytesIO(payload)
        start, first, next_offset = _read_utf8_chunk(stream, 0, 4)
        self.assertEqual(start, 0)
        self.assertEqual(first.decode("utf-8"), "Aя")
        self.assertEqual(next_offset, 3)

        start, second, next_offset = _read_utf8_chunk(stream, next_offset, 4)
        self.assertEqual(start, 3)
        self.assertEqual(second.decode("utf-8"), "🙂")
        self.assertEqual(next_offset, 7)

        start, third, next_offset = _read_utf8_chunk(stream, next_offset, 4)
        self.assertEqual(start, 7)
        self.assertEqual(third.decode("utf-8"), "Z")
        self.assertEqual(next_offset, len(payload))

    def test_offset_inside_multibyte_character_advances_to_next_boundary(self):
        payload = "Aя🙂Z".encode("utf-8")
        stream = io.BytesIO(payload)
        start, chunk, next_offset = _read_utf8_chunk(stream, 4, 4)
        self.assertEqual(start, 7)
        self.assertEqual(chunk.decode("utf-8"), "Z")
        self.assertEqual(next_offset, len(payload))


if __name__ == "__main__":
    unittest.main()

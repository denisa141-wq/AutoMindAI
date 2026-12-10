import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "backup"))
import secure_backup as sb


class SecureBackupTests(unittest.TestCase):
    def test_round_trip(self):
        plain = b"AutoMindAI backup payload\0" * 100
        self.assertEqual(
            sb.decrypt_bytes(sb.encrypt_bytes(plain, "correct horse"), "correct horse"),
            plain,
        )

    def test_wrong_password_and_tamper_fail(self):
        blob = bytearray(sb.encrypt_bytes(b"secret", "correct horse"))
        with self.assertRaises(Exception):
            sb.decrypt_bytes(bytes(blob), "wrong horse")
        blob[-1] ^= 1
        with self.assertRaises(Exception):
            sb.decrypt_bytes(bytes(blob), "correct horse")

    def test_rotation_and_failed_rotation_preserve_original(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "backup.amba"
            p.write_bytes(sb.encrypt_bytes(b"valuable data", "old password"))
            original = p.read_bytes()
            with self.assertRaises(Exception):
                sb.rotate_file(p, "bad password", "new password")
            self.assertEqual(p.read_bytes(), original)
            sb.rotate_file(p, "old password", "new password")
            self.assertEqual(sb.decrypt_bytes(p.read_bytes(), "new password"), b"valuable data")
            with self.assertRaises(Exception):
                sb.decrypt_bytes(p.read_bytes(), "old password")


if __name__ == "__main__":
    unittest.main()

import json
import tempfile
import unittest
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT_ROOT / "tools" / "learning" / "agent_lightning"))
from trajectory_export import TrajectoryError, export_jsonl, validate_record  # noqa: E402


class TrajectoryExportTests(unittest.TestCase):
    def record(self):
        return {
            "schema_version": 1,
            "episode_id": "synthetic-001",
            "task_type": "avatar_expression",
            "input": "Synthetic request: express curiosity.",
            "output": "Synthetic avatar state: curiosity=0.7.",
            "reward": 0.9,
            "checks": [{"name": "avatar_contract", "passed": True}],
            "classification": "synthetic",
            "created_at_utc": "2026-12-19T12:00:00Z",
        }

    def test_accepts_synthetic_record(self):
        self.assertEqual(validate_record(self.record())["episode_id"], "synthetic-001")

    def test_rejects_unknown_fields_to_prevent_data_leakage(self):
        item = self.record()
        item["user_email"] = "person@example.com"
        with self.assertRaisesRegex(TrajectoryError, "unsupported fields"):
            validate_record(item)

    def test_rejects_secret_patterns(self):
        item = self.record()
        item["input"] = "api_key=abc123"
        with self.assertRaisesRegex(TrajectoryError, "secret or personal identifier"):
            validate_record(item)

    def test_rejects_phone_like_identifier(self):
        item = self.record()
        item["output"] = "Contact +371 2000 0000"
        with self.assertRaises(TrajectoryError):
            validate_record(item)

    def test_creator_approved_requires_flag_and_id(self):
        item = self.record()
        item["classification"] = "creator_approved"
        item["approval_id"] = "approval-42"
        with self.assertRaisesRegex(TrajectoryError, "requires --allow"):
            validate_record(item)
        self.assertEqual(validate_record(item, allow_creator_approved=True)["approval_id"], "approval-42")

    def test_rejects_sensitive_approval_id(self):
        item = self.record()
        item["classification"] = "creator_approved"
        item["approval_id"] = "api_key=leaked"
        with self.assertRaisesRegex(TrajectoryError, "secret or personal identifier"):
            validate_record(item, allow_creator_approved=True)

    def test_creator_approved_requires_approval_id(self):
        item = self.record()
        item["classification"] = "creator_approved"
        with self.assertRaises(TrajectoryError):
            validate_record(item, allow_creator_approved=True)

    def test_rejects_non_finite_reward_and_boolean(self):
        for value in (float("nan"), float("inf"), -0.1, 1.1, True):
            item = self.record()
            item["reward"] = value
            with self.subTest(value=value), self.assertRaises(TrajectoryError):
                validate_record(item)

    def test_rejects_secret_in_model_metadata(self):
        item = self.record()
        item["model_id"] = "api_key=leaked"
        with self.assertRaises(TrajectoryError):
            validate_record(item)

    def test_rejects_unknown_task_and_schema(self):
        item = self.record()
        item["task_type"] = "execute_downloaded_script"
        with self.assertRaises(TrajectoryError):
            validate_record(item)
        item = self.record()
        item["schema_version"] = 2
        with self.assertRaises(TrajectoryError):
            validate_record(item)

    def test_export_is_atomic_and_offline(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "input.jsonl"
            destination = root / "out" / "training.jsonl"
            source.write_text(json.dumps(self.record()) + "\n", encoding="utf-8")
            self.assertEqual(export_jsonl(source, destination), 1)
            exported = json.loads(destination.read_text(encoding="utf-8"))
            self.assertEqual(exported["classification"], "synthetic")
            self.assertFalse(list(destination.parent.glob("*.tmp")))

    def test_rejects_duplicate_json_keys(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "input.jsonl"
            destination = root / "out.jsonl"
            payload = json.dumps(self.record())
            payload = payload[:-1] + ', "reward": 0.1}'
            source.write_text(payload + "\\n", encoding="utf-8")
            with self.assertRaisesRegex(TrajectoryError, "duplicate JSON key"):
                export_jsonl(source, destination)
            self.assertFalse(destination.exists())

    def test_rejects_whole_file_without_partial_output(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "input.jsonl"
            destination = root / "out.jsonl"
            good = self.record()
            bad = self.record()
            bad["output"] = "VIN 1HGCM82633A004352"
            source.write_text(json.dumps(good) + "\n" + json.dumps(bad) + "\n", encoding="utf-8")
            with self.assertRaises(TrajectoryError):
                export_jsonl(source, destination)
            self.assertFalse(destination.exists())


if __name__ == "__main__":
    unittest.main()

import json
import sys
import tempfile
import unittest
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(PROJECT_ROOT / "tools" / "learning" / "agent_lightning"))

from synthetic_trajectory_factory import (  # noqa: E402
    MAX_SYNTHETIC_RECORDS,
    build_synthetic_records,
    write_synthetic_dataset,
)
from trajectory_export import validate_record  # noqa: E402


class SyntheticTrajectoryFactoryTests(unittest.TestCase):
    def test_builds_only_synthetic_allowlisted_records(self):
        records = build_synthetic_records(10)
        self.assertEqual(len(records), 10)
        self.assertEqual(
            {record["classification"] for record in records},
            {"synthetic"},
        )
        self.assertEqual(
            {record["task_type"] for record in records},
            {
                "conversation",
                "avatar_expression",
                "voice_turn",
                "diagnostics_simulation",
                "code_task",
            },
        )
        for record in records:
            self.assertEqual(validate_record(record), record)
            self.assertNotIn("approval_id", record)

    def test_ids_are_unique_and_generation_is_deterministic(self):
        first = build_synthetic_records(7)
        second = build_synthetic_records(7)
        self.assertEqual(first, second)
        self.assertEqual(len({record["episode_id"] for record in first}), 7)


    def test_supports_disjoint_fixture_ranges_for_holdout(self):
        training = build_synthetic_records(8, start_index=0)
        holdout = build_synthetic_records(8, start_index=10000)
        training_text = {(row["input"], row["output"]) for row in training}
        holdout_text = {(row["input"], row["output"]) for row in holdout}
        self.assertTrue(training_text.isdisjoint(holdout_text))
        self.assertTrue(all(validate_record(row) == row for row in holdout))

    def test_rejects_invalid_record_counts(self):
        for count in (0, -1, MAX_SYNTHETIC_RECORDS + 1, True, 1.5):
            with self.subTest(count=count), self.assertRaises(ValueError):
                build_synthetic_records(count)

    def test_writes_validated_jsonl_without_external_input(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            destination = Path(temp_dir) / "nested" / "synthetic.jsonl"
            count = write_synthetic_dataset(destination, 5)
            self.assertEqual(count, 5)
            lines = destination.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(lines), 5)
            records = [json.loads(line) for line in lines]
            self.assertEqual(
                [record["episode_id"] for record in records],
                [f"synthetic-factory-v1-{index:06d}" for index in range(1, 6)],
            )
            self.assertTrue(all(record["classification"] == "synthetic" for record in records))

    def test_invalid_generation_preserves_existing_destination(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            destination = Path(temp_dir) / "synthetic.jsonl"
            destination.write_text("sentinel", encoding="utf-8")
            with self.assertRaises(ValueError):
                write_synthetic_dataset(destination, 0)
            self.assertEqual(destination.read_text(encoding="utf-8"), "sentinel")

            self.assertEqual(write_synthetic_dataset(destination, 1), 1)
            self.assertNotEqual(destination.read_text(encoding="utf-8"), "sentinel")

    def test_records_do_not_share_mutable_check_lists(self):
        records = build_synthetic_records(6)
        first = next(record for record in records if record["task_type"] == "conversation")
        second = next(record for record in records[5:] if record["task_type"] == "conversation")
        first["checks"][0]["passed"] = False
        self.assertTrue(second["checks"][0]["passed"])


if __name__ == "__main__":
    unittest.main()

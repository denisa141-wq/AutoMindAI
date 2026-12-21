import email.message
import importlib.util
import io
import pathlib
import tempfile
import unittest
from unittest import mock

MODULE_PATH = pathlib.Path(__file__).parents[1] / "tools" / "termux_agent" / "worker.py"
SPEC = importlib.util.spec_from_file_location("termux_worker", MODULE_PATH)
worker = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(worker)

class TermuxWorkerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        root = pathlib.Path(self.temp.name)
        worker.CONFIG = root
        worker.STATE_FILE = root / "seen_issues.json"

    def test_state_is_written_atomically_and_round_trips(self):
        state = {"42": {"phase": "claimed", "task": "status"}}
        worker.save_state(state)
        self.assertEqual(worker.load_state(), state)
        self.assertFalse((worker.CONFIG / "seen_issues.tmp").exists())

    def test_corrupt_state_fails_closed(self):
        worker.CONFIG.mkdir(parents=True, exist_ok=True)
        worker.STATE_FILE.write_text("{broken", encoding="utf-8")
        with self.assertRaises(SystemExit):
            worker.load_state()
        self.assertEqual(worker.STATE_FILE.read_text(encoding="utf-8"), "{broken")

    def test_legacy_list_state_is_migrated(self):
        worker.CONFIG.mkdir(parents=True, exist_ok=True)
        worker.STATE_FILE.write_text('[\"7\", \"8\"]', encoding="utf-8")
        state = worker.load_state()
        self.assertEqual(state["7"]["phase"], "done")
        self.assertEqual(state["8"]["phase"], "done")

    def test_http_403_diagnostic_includes_github_message_and_permission_hint(self):
        headers = email.message.Message()
        headers["X-GitHub-Request-Id"] = "TEST-REQUEST-ID"
        error = worker.urllib.error.HTTPError(
            "https://api.github.com/repos/owner/repo/issues/42/comments",
            403, "Forbidden", headers,
            io.BytesIO(b'{"message":"Resource not accessible by personal access token"}')
        )
        diagnostic = worker.format_http_error(error)
        self.assertIn("HTTP 403", diagnostic)
        self.assertIn("Resource not accessible by personal access token", diagnostic)
        self.assertIn("Issues: Read and write", diagnostic)
        self.assertIn("TEST-REQUEST-ID", diagnostic)

    def test_issue_marker_is_stable(self):
        self.assertEqual(worker.issue_marker(123), "<!-- automindai-termux-worker:issue:123 -->")

    def test_diagnose_uses_real_line_separators(self):
        with mock.patch.object(worker, "run", return_value=(0, "ok")):
            code, output = worker.execute("diagnose")
        self.assertEqual(code, 0)
        self.assertIn("$ git status", output)
        self.assertIn("\n$ git log", output)
        self.assertNotIn("\\\\n$ git log", output)

    def test_diffcheck_uses_real_line_separators(self):
        with mock.patch.object(worker, "run", return_value=(0, "")):
            code, output = worker.execute("diffcheck")
        self.assertEqual(code, 0)
        self.assertIn("\n$ git diff --cached --check", output)

    def test_unknown_task_never_runs_a_command(self):
        with mock.patch.object(worker, "run") as run_command:
            code, output = worker.execute("arbitrary shell text")
        self.assertEqual(code, 2)
        self.assertIn("не разрешена", output)
        run_command.assert_not_called()

    def test_claimed_task_after_restart_is_not_reexecuted(self):
        state = {"42": {"phase": "claimed", "task": "build"}}
        issue = {"number": 42, "title": "[termux-agent] build",
                 "user": {"login": worker.OWNER}}
        with mock.patch.object(worker, "execute") as execute, \
             mock.patch.object(worker, "find_existing_report", return_value=777), \
             mock.patch.object(worker, "request", return_value={}):
            worker.process_issue(issue, "token", state)
        execute.assert_not_called()
        self.assertEqual(state["42"]["phase"], "done")
        self.assertEqual(state["42"]["code"], 125)

    def test_existing_comment_prevents_duplicate_post(self):
        state = {"42": {"phase": "result_ready", "task": "status",
                        "code": 0, "output": "clean"}}
        issue = {"number": 42, "title": "[termux-agent] status",
                 "user": {"login": worker.OWNER}}
        with mock.patch.object(worker, "find_existing_report", return_value=777), \
             mock.patch.object(worker, "request", return_value={}) as request:
            worker.process_issue(issue, "token", state)
        methods = [call.args[2] if len(call.args) > 2 else "GET"
                   for call in request.call_args_list]
        self.assertEqual(methods, ["PATCH"])
        self.assertEqual(state["42"]["phase"], "done")


    def test_report_chunk_ends_on_utf8_boundary_and_offsets_are_exact(self):
        payload = "Aя🙂Z".encode("utf-8")
        stream = io.BytesIO(payload)
        start, first, next_offset = worker._read_utf8_chunk(stream, 0, 4)
        self.assertEqual((start, first.decode("utf-8"), next_offset), (0, "Aя", 3))

        start, second, next_offset = worker._read_utf8_chunk(stream, next_offset, 4)
        self.assertEqual((start, second.decode("utf-8"), next_offset), (3, "🙂", 7))

        start, third, next_offset = worker._read_utf8_chunk(stream, next_offset, 4)
        self.assertEqual((start, third.decode("utf-8"), next_offset), (7, "Z", len(payload)))

    def test_report_chunk_offset_inside_multibyte_character_advances_safely(self):
        payload = "Aя🙂Z".encode("utf-8")
        stream = io.BytesIO(payload)
        start, chunk, next_offset = worker._read_utf8_chunk(stream, 4, 4)
        self.assertEqual((start, chunk.decode("utf-8"), next_offset), (7, "Z", len(payload)))

if __name__ == "__main__":
    unittest.main()

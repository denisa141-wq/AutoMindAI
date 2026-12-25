from __future__ import annotations

import os
import subprocess
from pathlib import Path

import pytest

from tools.evolution.exact_diff import DiffError, _repository_slug, build_exact_diff


def _git(root: Path, *args: str) -> str:
    return subprocess.check_output(["git", "-C", str(root), *args], text=True).strip()


def _commit(root: Path, message: str) -> str:
    subprocess.run(["git", "-C", str(root), "add", "-A"], check=True)
    subprocess.run(["git", "-C", str(root), "commit", "-m", message], check=True,
                   stdout=subprocess.DEVNULL)
    return _git(root, "rev-parse", "HEAD")


def _repo(tmp_path: Path) -> Path:
    root = tmp_path / "repo"
    root.mkdir()
    subprocess.run(["git", "init", "-q", str(root)], check=True)
    subprocess.run(["git", "-C", str(root), "config", "user.email", "test@example.invalid"], check=True)
    subprocess.run(["git", "-C", str(root), "config", "user.name", "Test"], check=True)
    (root / "runner.sh").write_bytes(b"#!/bin/sh\necho safe\n")
    (root / "payload.bin").write_bytes(b"\x00old-binary")
    (root / "line.txt").write_bytes(b"old-without-newline")
    base = _commit(root, "base")
    subprocess.run(["git", "-C", str(root), "remote", "add", "origin", "https://github.com/denisa141-wq/AutoMindAI.git"], check=True)
    os.chmod(root / "runner.sh", 0o755)
    (root / "payload.bin").write_bytes(b"\x00new-binary-content")
    (root / "line.txt").write_bytes(b"new-with-final-newline\n")
    (root / "added.txt").write_text("new file\n", encoding="utf-8")
    _commit(root, "metadata and content changes")
    (root / ".base-sha").write_text(base, encoding="ascii")
    return root


def test_exact_diff_includes_modes_binary_hashes_and_final_newline(tmp_path: Path):
    root = _repo(tmp_path)
    base = (root / ".base-sha").read_text(encoding="ascii")
    head = _git(root, "rev-parse", "HEAD")
    (root / ".base-sha").unlink()
    report = build_exact_diff(root, base, head)

    by_path = {item["path"]: item for item in report["files"]}
    assert set(by_path) == {"runner.sh", "payload.bin", "line.txt", "added.txt"}

    mode_change = by_path["runner.sh"]
    assert mode_change["status"] == "mode_changed"
    assert mode_change["old"]["mode"] == "100644"
    assert mode_change["new"]["mode"] == "100755"

    binary = by_path["payload.bin"]
    assert binary["old"]["binary"] is True
    assert binary["new"]["binary"] is True
    assert binary["old"]["size_bytes"] != binary["new"]["size_bytes"]
    assert binary["old"]["sha256"] != binary["new"]["sha256"]

    newline = by_path["line.txt"]
    assert newline["old"]["final_newline"] is False
    assert newline["new"]["final_newline"] is True

    assert by_path["added.txt"]["old"] is None
    assert by_path["added.txt"]["new"]["size_bytes"] > 0
    assert len(report["diff_sha256"]) == 64


def test_exact_diff_rejects_dirty_worktree_and_invalid_sha(tmp_path: Path):
    root = _repo(tmp_path)
    base = (root / ".base-sha").read_text(encoding="ascii")
    head = _git(root, "rev-parse", "HEAD")
    (root / ".base-sha").unlink()
    (root / "uncommitted.txt").write_text("not committed", encoding="utf-8")
    with pytest.raises(DiffError, match="clean"):
        build_exact_diff(root, base, head)

    (root / "uncommitted.txt").unlink()
    with pytest.raises(DiffError, match="full lowercase"):
        build_exact_diff(root, "deadbeef", head)


def test_exact_diff_digest_is_deterministic(tmp_path: Path):
    root = _repo(tmp_path)
    base = (root / ".base-sha").read_text(encoding="ascii")
    head = _git(root, "rev-parse", "HEAD")
    (root / ".base-sha").unlink()
    first = build_exact_diff(root, base, head)
    second = build_exact_diff(root, base, head)
    assert first["diff_sha256"] == second["diff_sha256"]
    assert first["patch_sha256"] == second["patch_sha256"]


def test_repository_slug_is_derived_from_supported_github_remotes(tmp_path: Path):
    root = _repo(tmp_path)
    assert _repository_slug(root) == "denisa141-wq/AutoMindAI"
    subprocess.run(["git", "-C", str(root), "remote", "set-url", "origin",
                    "git@github.com:owner/project.git"], check=True)
    assert _repository_slug(root) == "owner/project"
    subprocess.run(["git", "-C", str(root), "remote", "set-url", "origin",
                    "https://example.invalid/owner/project.git"], check=True)
    with pytest.raises(DiffError, match="GitHub"):
        _repository_slug(root)

from __future__ import annotations

import subprocess
from pathlib import Path

from tools.evolution.exact_diff import build_exact_diff
from tools.evolution.owner_approval import verify_exact_diff_approval
from training_engine import approval


def _git(root: Path, *args: str) -> str:
    return subprocess.check_output(["git", "-C", str(root), *args], text=True).strip()


def test_exact_diff_owner_signature_verifies_only_current_clean_head(tmp_path: Path):
    root = tmp_path / "repo"
    root.mkdir()
    subprocess.run(["git", "init", "-q", str(root)], check=True)
    subprocess.run(["git", "-C", str(root), "config", "user.email", "test@example.invalid"], check=True)
    subprocess.run(["git", "-C", str(root), "config", "user.name", "Test"], check=True)
    subprocess.run(["git", "-C", str(root), "remote", "add", "origin",
                    "https://github.com/denisa141-wq/AutoMindAI.git"], check=True)

    source = root / "source.txt"
    source.write_text("before", encoding="utf-8")
    subprocess.run(["git", "-C", str(root), "add", "source.txt"], check=True)
    subprocess.run(["git", "-C", str(root), "commit", "-m", "base"], check=True,
                   stdout=subprocess.DEVNULL)
    base = _git(root, "rev-parse", "HEAD")

    source.write_text("after\n", encoding="utf-8")
    subprocess.run(["git", "-C", str(root), "add", "source.txt"], check=True)
    subprocess.run(["git", "-C", str(root), "commit", "-m", "head"], check=True,
                   stdout=subprocess.DEVNULL)
    head = _git(root, "rev-parse", "HEAD")

    report = build_exact_diff(root, base, head)
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    password = b"offline-test-only"
    approval.generate_keys(private_key, public_key, password)
    message = approval.source_change_approval_message(
        "denisa141-wq/AutoMindAI", base, head, report["diff_sha256"],
        [item["path"] for item in report["files"]], "apply",
    )
    signature = approval.sign(private_key, password, message)

    assert verify_exact_diff_approval(
        root, "denisa141-wq/AutoMindAI", base, head, "apply", signature, public_key
    )
    assert not verify_exact_diff_approval(
        root, "denisa141-wq/AutoMindAI", base, head, "merge", signature, public_key
    )
    assert not verify_exact_diff_approval(
        root, "denisa141-wq/AutoMindAI", base, head, "apply", "bad-signature", public_key
    )

    source.write_text("uncommitted change", encoding="utf-8")
    assert not verify_exact_diff_approval(
        root, "denisa141-wq/AutoMindAI", base, head, "apply", signature, public_key
    )


    assert not verify_exact_diff_approval(
        root, "another-owner/another-repo", base, head, "apply", signature, public_key
    )

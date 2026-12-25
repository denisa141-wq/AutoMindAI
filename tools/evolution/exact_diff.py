"""Build a content- and metadata-complete digest for a Git commit diff.

The digest covers file modes, binary blob sizes and SHA-256 values, text final-newline
state, and the complete binary-capable Git patch. It fails closed on dirty worktrees,
unsupported Git objects, invalid commits, and oversized inputs.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path
from typing import Any

MAX_FILE_BYTES = 128 * 1024 * 1024
MAX_TOTAL_BLOB_BYTES = 512 * 1024 * 1024
MAX_PATCH_BYTES = 128 * 1024 * 1024


class DiffError(RuntimeError):
    """The requested commit diff cannot be represented safely."""


def _git(root: Path, *args: str) -> bytes:
    try:
        result = subprocess.run(
            ["git", "-C", str(root), *args],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            check=False,
        )
    except OSError as error:
        raise DiffError(f"Git could not be started: {error}") from error
    if result.returncode != 0:
        detail = result.stderr.decode("utf-8", "replace").strip()
        raise DiffError(f"Git command failed: {detail or result.returncode}")
    return result.stdout


def _resolve_commit(root: Path, value: str) -> str:
    if not isinstance(value, str) or not re.fullmatch(r"(?:[a-f0-9]{40}|[a-f0-9]{64})", value):
        raise DiffError("base and head must be full lowercase commit SHAs")
    resolved = _git(root, "rev-parse", "--verify", f"{value}^{{commit}}").decode().strip()
    if resolved != value:
        raise DiffError("commit SHA did not resolve exactly")
    return resolved


def _tree_entry(root: Path, commit: str, path: str) -> dict[str, str] | None:
    raw = _git(root, "--literal-pathspecs", "ls-tree", "-z", commit, "--", path)
    if not raw:
        return None
    records = [record for record in raw.split(b"\0") if record]
    if len(records) != 1:
        raise DiffError(f"changed path has an ambiguous tree entry: {path}")
    metadata, returned_path = records[0].split(b"\t", 1)
    if returned_path.decode("utf-8", "strict") != path:
        raise DiffError(f"Git returned a different path for {path}")
    mode, object_type, object_sha = metadata.decode("ascii").split(" ")
    if object_type != "blob":
        raise DiffError(f"unsupported non-blob Git object for {path}")
    return {"mode": mode, "blob_sha": object_sha}


def _blob_metadata(root: Path, entry: dict[str, str] | None, path: str) -> dict[str, Any] | None:
    if entry is None:
        return None
    data = _git(root, "cat-file", "blob", entry["blob_sha"])
    if len(data) > MAX_FILE_BYTES:
        raise DiffError(f"changed file exceeds the per-file size limit: {path}")
    binary = b"\0" in data
    return {
        "mode": entry["mode"],
        "git_blob_sha": entry["blob_sha"],
        "size_bytes": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "binary": binary,
        "final_newline": None if binary else (bool(data) and data.endswith(b"\n")),
    }



def _repository_slug(root: Path) -> str:
    remote = _git(root, "remote", "get-url", "origin").decode("utf-8", "strict").strip()
    if remote.startswith("git@github.com:"):
        slug = remote[len("git@github.com:"):]
    elif remote.startswith("ssh://git@github.com/"):
        slug = remote[len("ssh://git@github.com/"):]
    elif remote.startswith("https://github.com/"):
        slug = remote[len("https://github.com/"):]
    else:
        raise DiffError("origin must be a GitHub owner/repository remote")
    if slug.endswith(".git"):
        slug = slug[:-4]
    if not re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", slug):
        raise DiffError("origin remote is not a canonical GitHub owner/repository")
    return slug

def build_exact_diff(repo: Path, base_sha: str, head_sha: str) -> dict[str, Any]:
    root = Path(repo).resolve(strict=True)
    base = _resolve_commit(root, base_sha)
    head = _resolve_commit(root, head_sha)
    if base == head:
        raise DiffError("base and head commits must differ")
    if _git(root, "status", "--porcelain", "--untracked-files=all"):
        raise DiffError("worktree must be clean before generating an approval digest")

    raw_paths = _git(root, "diff", "--name-only", "-z", "--no-renames", base, head, "--")
    try:
        paths = [item.decode("utf-8", "strict") for item in raw_paths.split(b"\0") if item]
    except UnicodeDecodeError as error:
        raise DiffError("changed paths must be valid UTF-8") from error
    paths = sorted(set(paths), key=lambda item: item.encode("utf-8"))
    if not paths or len(paths) > 1000:
        raise DiffError("diff must contain between 1 and 1000 changed paths")

    files: list[dict[str, Any]] = []
    total_blob_bytes = 0
    for path in paths:
        if not path or path.startswith("/") or any(part in {"", ".", ".."} for part in path.split("/")):
            raise DiffError(f"non-canonical changed path: {path!r}")
        old = _blob_metadata(root, _tree_entry(root, base, path), path)
        new = _blob_metadata(root, _tree_entry(root, head, path), path)
        if old is None and new is None:
            raise DiffError(f"changed path is missing from both commits: {path}")
        total_blob_bytes += (old["size_bytes"] if old else 0) + (new["size_bytes"] if new else 0)
        if total_blob_bytes > MAX_TOTAL_BLOB_BYTES:
            raise DiffError("combined changed-blob size exceeds the safety limit")
        if old is None:
            status = "added"
        elif new is None:
            status = "deleted"
        elif old["mode"] != new["mode"] and old["sha256"] == new["sha256"]:
            status = "mode_changed"
        else:
            status = "modified"
        files.append({"path": path, "status": status, "old": old, "new": new})

    patch = _git(root, "diff", "--binary", "--full-index", "--no-ext-diff",
                 "--no-renames", base, head, "--")
    if len(patch) > MAX_PATCH_BYTES:
        raise DiffError("binary-capable Git patch exceeds the safety limit")
    patch_sha256 = hashlib.sha256(patch).hexdigest()
    canonical = {
        "schema_version": 1,
        "base_sha": base,
        "head_sha": head,
        "files": files,
        "patch_size_bytes": len(patch),
        "patch_sha256": patch_sha256,
    }
    encoded = json.dumps(canonical, ensure_ascii=False, sort_keys=True,
                         separators=(",", ":")).encode("utf-8")
    digest = hashlib.sha256(
        b"AutoMindAI exact diff v1\n" + encoded + b"\n" + patch
    ).hexdigest()
    return {**canonical, "diff_sha256": digest}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--base", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--repository", help="GitHub owner/repository; defaults to origin")
    parser.add_argument("--approval-action", choices=("apply", "merge"))
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    try:
        report = build_exact_diff(args.repo, args.base, args.head)
        if args.approval_action:
            repository = args.repository or _repository_slug(args.repo)
            report["repository"] = repository
            sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
            from training_engine.approval import source_change_approval_message
            payload = source_change_approval_message(
                repository, report["base_sha"], report["head_sha"],
                report["diff_sha256"], [item["path"] for item in report["files"]],
                args.approval_action,
            )
            report["owner_approval_payload_base64"] = base64.b64encode(payload).decode("ascii")
        output = json.dumps(report, ensure_ascii=False, sort_keys=True, indent=2) + "\n"
        if args.output:
            args.output.write_text(output, encoding="utf-8")
        else:
            sys.stdout.write(output)
        return 0
    except (DiffError, OSError, UnicodeError, ValueError) as error:
        print(f"exact diff rejected: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

"""Fail-closed verifier for Ed25519 approvals of exact Git commit diffs."""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from tools.evolution.exact_diff import DiffError, _git, _repository_slug, build_exact_diff
from training_engine.approval import verify_source_change_approval


def verify_exact_diff_approval(
    repo: Path,
    repository: str,
    base_sha: str,
    head_sha: str,
    action: str,
    signature: str,
    public_key_path: Path,
) -> bool:
    """Recompute the current branch diff before verifying its exact owner signature."""
    try:
        root = Path(repo).resolve(strict=True)
        if _repository_slug(root) != repository:
            return False
        if _git(root, "rev-parse", "HEAD").decode("ascii").strip() != head_sha:
            return False
        _git(root, "merge-base", "--is-ancestor", base_sha, head_sha)
        report = build_exact_diff(root, base_sha, head_sha)
        files = [item["path"] for item in report["files"]]
        return verify_source_change_approval(
            public_key_path,
            repository,
            report["base_sha"],
            report["head_sha"],
            report["diff_sha256"],
            files,
            signature,
            action,
        )
    except (DiffError, OSError, UnicodeError, TypeError, ValueError):
        return False


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--repository", help="GitHub owner/repository; defaults to origin")
    parser.add_argument("--base", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--action", choices=("apply", "merge"), required=True)
    parser.add_argument("--signature", required=True)
    parser.add_argument("--public-key", type=Path, required=True)
    args = parser.parse_args()
    try:
        repository = args.repository or _repository_slug(args.repo)
        approved = verify_exact_diff_approval(
            args.repo, repository, args.base, args.head, args.action,
            args.signature, args.public_key,
        )
        print(json.dumps({"approved": approved, "action": args.action}, sort_keys=True))
        return 0 if approved else 2
    except (DiffError, OSError, UnicodeError, ValueError) as error:
        print(f"owner approval rejected: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())

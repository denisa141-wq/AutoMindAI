#!/usr/bin/env bash
# Safe repository cleanup. Default mode is a dry run; deletion requires --apply.
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"

MODE="${1:-}"
if [[ "$MODE" != "" && "$MODE" != "--apply" ]]; then
    echo "Usage: $0 [--apply]" >&2
    exit 2
fi

if [[ -n "$(git status --porcelain)" ]]; then
    echo "Working tree is not clean. Commit or stash changes first." >&2
    exit 1
fi

TARGETS=(
    "releases"
    "archives"
    "legacy"
    "AutoMindAI-All-Patches-*.zip"
    "AutoMindAI-Full-Project-*.zip"
)

echo "The following tracked historical material is selected:"
for target in "${TARGETS[@]}"; do
    git ls-files -- "$target"
done

echo
echo "The root file ПРОЧИТАТЬ_ПЕРЕД_ПРОВЕРКОЙ.txt is intentionally preserved."
if [[ "$MODE" != "--apply" ]]; then
    echo "Dry run only. Re-run with --apply to create a restore tag and stage removals."
    exit 0
fi

TAG="pre-cleanup-$(date +%Y%m%d-%H%M%S)"
if git rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then
    echo "Refusing to overwrite existing tag: $TAG" >&2
    exit 1
fi

git tag "$TAG" HEAD
echo "Created restore tag: $TAG"

for target in "${TARGETS[@]}"; do
    git rm -r -q --ignore-unmatch -- "$target"
done

echo "Historical material is staged for removal, not committed."
echo "Review with: git status --short"
echo "Restore before committing with: git reset --hard $TAG"
echo "After review, run the full build and tests before committing."

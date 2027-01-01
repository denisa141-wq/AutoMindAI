#!/usr/bin/env bash
# Always build the newest origin/main commit in a clean, isolated worktree.
# Existing development worktrees are never reset, cleaned, or overwritten.
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
cd "$ROOT"
REMOTE="${AUTOMINDAI_GIT_REMOTE:-origin}"
BRANCH="${AUTOMINDAI_GIT_BRANCH:-main}"
if [[ "$REMOTE" != "origin" || "$BRANCH" != "main" ]]; then
  echo "ERROR: Android production builds are pinned to origin/main." >&2
  exit 2
fi

COMMON_DIR="$(git rev-parse --git-common-dir)"
if [[ "$COMMON_DIR" != /* ]]; then
  COMMON_DIR="$ROOT/$COMMON_DIR"
fi
mkdir -p "$COMMON_DIR"
if ! command -v flock >/dev/null 2>&1; then
  echo "ERROR: flock is required to serialize server APK builds." >&2
  exit 2
fi
exec 9>"$COMMON_DIR/automindai-main-apk-build.lock"
if ! flock -n 9; then
  echo "ERROR: another AutoMindAI main APK build is already running." >&2
  exit 2
fi

git fetch --prune "$REMOTE" "$BRANCH"
TARGET_SHA="$(git rev-parse --verify "$REMOTE/$BRANCH^{commit}")"
ROOT_PARENT="$(dirname "$ROOT")"
WORKTREE="${AUTOMINDAI_MAIN_BUILD_WORKTREE:-$ROOT_PARENT/AutoMindAI-main-build}"
WORKTREE_PARENT="$(dirname "$WORKTREE")"
mkdir -p "$WORKTREE_PARENT"
WORKTREE_PARENT="$(cd "$WORKTREE_PARENT" && pwd -P)"
WORKTREE="$WORKTREE_PARENT/$(basename "$WORKTREE")"

if [[ -L "$WORKTREE" ]]; then
  echo "ERROR: refusing to use a symlink as the main build worktree: $WORKTREE" >&2
  exit 2
fi

if [[ -e "$WORKTREE" ]]; then
  WORKTREE_TOP="$(git -C "$WORKTREE" rev-parse --show-toplevel 2>/dev/null || true)"
  if [[ "$WORKTREE_TOP" != "$WORKTREE" ]]; then
    echo "ERROR: the configured main build path is not a worktree: $WORKTREE" >&2
    exit 2
  fi
  WORKTREE_COMMON="$(git -C "$WORKTREE" rev-parse --git-common-dir)"
  if [[ "$WORKTREE_COMMON" != "$COMMON_DIR" ]]; then
    echo "ERROR: the configured worktree belongs to another Git repository." >&2
    exit 2
  fi
  if [[ -n "$(git -C "$WORKTREE" status --porcelain --untracked-files=normal)" ]]; then
    echo "ERROR: main build worktree contains local changes; preserving it and refusing to reset it." >&2
    git -C "$WORKTREE" status --short >&2
    exit 2
  fi
  git -C "$WORKTREE" checkout --detach "$TARGET_SHA"
else
  git worktree add --detach "$WORKTREE" "$TARGET_SHA"
fi

ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-/opt/android-sdk}}"
export ANDROID_HOME ANDROID_SDK_ROOT="$ANDROID_HOME"
export AUTOMINDAI_REQUIRE_MAIN=1
export AUTOMINDAI_EXPECTED_SOURCE_REVISION="$TARGET_SHA"

echo "AutoMindAI APK source: $TARGET_SHA"
echo "Isolated build worktree: $WORKTREE"
cd "$WORKTREE"
bash tools/build_android_verified.sh
cd "$ROOT"

git fetch --prune "$REMOTE" "$BRANCH"
LATEST_MAIN="$(git rev-parse --verify "$REMOTE/$BRANCH^{commit}")"
if [[ "$LATEST_MAIN" != "$TARGET_SHA" ]]; then
  echo "ERROR: main advanced during the build. Do not distribute this APK; rerun the wrapper." >&2
  echo "Built from: $TARGET_SHA" >&2
  echo "Current:    $LATEST_MAIN" >&2
  exit 3
fi

echo
echo "CURRENT MAIN APK:"
cat "$WORKTREE/android/app/build/verified/BUILD-INFO.txt"
echo "APK directory: $WORKTREE/android/app/build/verified"

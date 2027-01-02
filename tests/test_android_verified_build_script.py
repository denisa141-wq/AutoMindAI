"""End-to-end regression tests for the fail-closed Android APK release path."""
from __future__ import annotations

import json
import os
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def run(args, cwd: Path, *, env=None, check=True):
    merged = os.environ.copy()
    if env:
        merged.update({key: str(value) for key, value in env.items()})
    result = subprocess.run(
        args, cwd=cwd, env=merged, capture_output=True, text=True, check=False
    )
    if check and result.returncode:
        raise AssertionError(
            f"command failed ({result.returncode}): {args}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result


def git(cwd: Path, *args: str, check=True):
    return run(["git", *args], cwd, check=check)


def commit(cwd: Path, message: str):
    git(cwd, "add", "-A")
    git(cwd, "commit", "-m", message)
    return git(cwd, "rev-parse", "HEAD").stdout.strip()


def make_fixture(tmp_path: Path):
    remote = tmp_path / "origin.git"
    seed = tmp_path / "repo"
    git(tmp_path, "init", "--bare", "--initial-branch=main", str(remote))
    git(tmp_path, "init", "--initial-branch=main", str(seed))
    git(seed, "config", "user.name", "AutoMindAI test")
    git(seed, "config", "user.email", "automindai-tests@example.invalid")

    (seed / "tools").mkdir()
    shutil.copy2(ROOT / "tools/verify_android_main_revision.sh", seed / "tools/")
    shutil.copy2(ROOT / "tools/build_android_verified.sh", seed / "tools/")
    shutil.copy2(ROOT / "tools/artifact_registry.py", seed / "tools/")
    for path in (seed / "tools").glob("*.sh"):
        path.chmod(0o755)
    (seed / "android/app").mkdir(parents=True)
    (seed / "android/app/build.gradle.kts").write_text(
        'val autoMindAiVersionName = "0.4.1"\n', encoding="utf-8"
    )
    (seed / ".gitignore").write_text("android/app/build/\nandroid/gradlew\n", encoding="utf-8")
    (seed / "README.md").write_text("AutoMindAI test fixture\n", encoding="utf-8")
    commit(seed, "initial current main")
    git(seed, "remote", "add", "origin", str(remote))
    git(seed, "push", "-u", "origin", "main")

    advance = tmp_path / "advance-main"
    run(["git", "clone", str(remote), str(advance)], tmp_path)
    git(advance, "config", "user.name", "AutoMindAI test")
    git(advance, "config", "user.email", "automindai-tests@example.invalid")

    sdk = tmp_path / "android-sdk"
    build_tools = sdk / "build-tools/37.0.0"
    build_tools.mkdir(parents=True)

    # Model validation is exercised without downloading or storing 609 MB per
    # fixture. The test-only sha256sum/unzip shims report the pinned model
    # metadata while real APK and artifact hashes still use /usr/bin/sha256sum.
    model_sha256 = "9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031"
    model_bytes = 639446688
    runner_temp = tmp_path / "runner-temp"
    model_root = runner_temp / f"automindai-model-assets-{git(seed, 'rev-parse', 'HEAD').stdout.strip()}"
    model_path = model_root / "models/qwen3-0.6b-q8_0.gguf"
    model_path.parent.mkdir(parents=True)
    with model_path.open("wb") as model_file:
        model_file.truncate(model_bytes)

    fake_bin = tmp_path / "fake-bin"
    fake_bin.mkdir()
    (fake_bin / "sha256sum").write_text(
        """#!/usr/bin/env bash
set -euo pipefail
if [[ "$#" -eq 0 ]]; then
  printf '%s  -\\n' "$AUTOMINDAI_TEST_MODEL_SHA256"
elif [[ "$#" -eq 1 && "$1" == *qwen3-0.6b-q8_0.gguf ]]; then
  printf '%s  %s\\n' "$AUTOMINDAI_TEST_MODEL_SHA256" "$1"
else
  exec /usr/bin/sha256sum "$@"
fi
""",
        encoding="utf-8",
    )
    (fake_bin / "unzip").write_text(
        """#!/usr/bin/env bash
set -euo pipefail
if [[ "$1" == "-p" ]]; then
  exit 0
elif [[ "$1" == "-l" ]]; then
  echo "Archive: $2"
  echo "Length Date Time Name"
  echo "639446688 0 0 assets/models/qwen3-0.6b-q8_0.gguf"
else
  exit 2
fi
""",
        encoding="utf-8",
    )
    (fake_bin / "curl").write_text(
        """#!/usr/bin/env bash
set -euo pipefail
output=""
while [[ "$#" -gt 0 ]]; do
  case "$1" in
    --output|-o)
      output="$2"
      shift 2
      ;;
    *)
      shift
      ;;
  esac
done
if [[ -z "$output" ]]; then
  echo "fake curl expected --output" >&2
  exit 2
fi
mkdir -p "$(dirname "$output")"
truncate -s 639446688 "$output"
""",
        encoding="utf-8",
    )
    for tool in fake_bin.iterdir():
        tool.chmod(0o755)

    aapt = build_tools / "aapt"
    aapt.write_text(
        """#!/usr/bin/env bash
set -euo pipefail
if [[ "$1" == "dump" && "$2" == "badging" ]]; then
  cat "$3.badging"
elif [[ "$1" == "dump" && "$2" == "xmltree" ]]; then
  cat "$3.xmltree"
else
  echo "unexpected fake aapt arguments: $*" >&2
  exit 2
fi
""",
        encoding="utf-8",
    )
    signer_sha256 = "f125bfe8830ddcce75dbae38ed8f78170252c54b012b3787e17c309c058a4386"
    (build_tools / "apksigner").write_text(
        f"""#!/usr/bin/env bash
set -euo pipefail
if [[ "$1" == "verify" ]]; then
  echo "V2 Signer: certificate SHA-256 digest: {signer_sha256}"
fi
""",
        encoding="utf-8",
    )
    (build_tools / "zipalign").write_text(
        """#!/usr/bin/env bash
set -euo pipefail
exit 0
""",
        encoding="utf-8",
    )
    for tool in (build_tools / "aapt", build_tools / "apksigner", build_tools / "zipalign"):
        tool.chmod(0o755)

    gradlew = seed / "android/gradlew"
    gradlew.parent.mkdir(parents=True, exist_ok=True)
    gradlew_content = """#!/usr/bin/env bash
set -euo pipefail
REPO_ROOT="$(git rev-parse --show-toplevel)"
mkdir -p "$REPO_ROOT/android/app/build"
rm -rf "$REPO_ROOT/android/app/build/verified"
printf '%s\\n' "$@" > "$REPO_ROOT/android/app/build/gradle-args.txt"
[[ " $* " == *" --no-build-cache "* ]]
[[ " $* " == *" clean "* ]]
[[ " $* " == *" :app:verifyDebugApkBuild "* ]]
FULL_SHA="$(git rev-parse HEAD)"
SHORT_SHA="@@{FULL_SHA:0:12}"
VERSION_CODE="$(git rev-list --count HEAD)"
BASE_VERSION="$(sed -n 's/^val autoMindAiVersionName = "\\([^"]*\\)"/\\1/p' "$REPO_ROOT/android/app/build.gradle.kts")"
VERSION_NAME="@@{BASE_VERSION}+@@{SHORT_SHA}"

if [[ -n "$ADVANCE_MAIN_REPO" ]]; then
  git -C "$ADVANCE_MAIN_REPO" checkout main >/dev/null
  git -C "$ADVANCE_MAIN_REPO" commit --allow-empty -m "main advanced during APK build" >/dev/null
  git -C "$ADVANCE_MAIN_REPO" push origin main >/dev/null
fi

OUT="$REPO_ROOT/android/app/build/outputs/apk/debug/app-debug.apk"
mkdir -p "$(dirname "$OUT")"
printf 'APK generated by current invocation\\nsource=%s\\nmarker=%s\\n' "$FULL_SHA" "$APK_BUILD_MARKER" > "$OUT"
printf "package: name='com.automindai' versionCode='%s' versionName='%s'\\n" "$VERSION_CODE" "$VERSION_NAME" > "$OUT.badging"
printf 'com.automindai.SOURCE_REVISION=%s\\n' "$FULL_SHA" > "$OUT.xmltree"

mkdir -p "$REPO_ROOT/android/app/build/test-results/testDebugUnitTest"
mkdir -p "$REPO_ROOT/android/app/build/reports"
cat > "$REPO_ROOT/android/app/build/test-results/testDebugUnitTest/TEST-fixture.xml" <<'XML'
<testsuite tests="3" failures="0" errors="0" skipped="0"></testsuite>
XML
printf '{"version":1,"runs":[]}' > "$REPO_ROOT/android/app/build/reports/lint-results-debug.sarif"
""".replace("@@{", chr(36) + "{")
    gradlew.write_text(gradlew_content, encoding="utf-8")
    gradlew.chmod(0o755)

    env = {
        "ANDROID_HOME": sdk,
        "ANDROID_SDK_ROOT": sdk,
        "AUTOMINDAI_ARTIFACT_REGISTRY_DIR": tmp_path / "registry",
        "PATH": str(fake_bin) + ":" + os.environ.get("PATH", ""),
        "HOME": tmp_path / "home",
        "RUNNER_TEMP": runner_temp,
        "AUTOMINDAI_TEST_MODEL_SHA256": model_sha256,
        "APK_BUILD_MARKER": "first",
        "ADVANCE_MAIN_REPO": "",
    }
    Path(env["HOME"]).mkdir()
    return seed, advance, remote, env


def run_builder(repo: Path, env, **overrides):
    values = dict(env)
    values.update(overrides)
    return run(["bash", "tools/build_android_verified.sh"], repo, env=values, check=False)


def test_refuses_stale_checkout_when_main_has_advanced(tmp_path):
    repo, advance, _remote, env = make_fixture(tmp_path)
    old_sha = git(repo, "rev-parse", "HEAD").stdout.strip()
    git(advance, "commit", "--allow-empty", "-m", "new main version")
    git(advance, "push", "origin", "main")
    result = run_builder(repo, env)

    assert result.returncode == 2
    assert "not the current origin/main" in result.stderr
    assert old_sha in result.stderr
    assert not (repo / "android/app/build/gradle-args.txt").exists()
    assert not (Path(env["AUTOMINDAI_ARTIFACT_REGISTRY_DIR"]) / "registry.json").exists()


def test_refuses_dirty_worktree_before_gradle_runs(tmp_path):
    repo, _advance, _remote, env = make_fixture(tmp_path)
    (repo / "README.md").write_text("locally modified\n", encoding="utf-8")
    result = run_builder(repo, env)

    assert result.returncode == 2
    assert "source tree is not clean" in result.stderr
    assert not (repo / "android/app/build/gradle-args.txt").exists()


def test_only_confirmed_detached_current_main_is_accepted(tmp_path):
    repo, _advance, _remote, env = make_fixture(tmp_path)
    expected = git(repo, "rev-parse", "HEAD").stdout.strip()
    git(repo, "checkout", "--detach", expected)
    helper = run(
        ["bash", "tools/verify_android_main_revision.sh"], repo,
        env={**env, "AUTOMINDAI_EXPECTED_SOURCE_REVISION": expected}, check=False
    )

    assert helper.returncode == 0, helper.stderr
    assert helper.stdout.strip() == expected


def test_refuses_local_feature_branch_even_when_it_points_at_main(tmp_path):
    repo, _advance, _remote, env = make_fixture(tmp_path)
    git(repo, "checkout", "-b", "feature/stale-local-build")
    result = run(["bash", "tools/verify_android_main_revision.sh"], repo, env=env, check=False)

    assert result.returncode == 2
    assert "must use branch 'main'" in result.stderr


def test_repeated_builds_remove_old_apks_and_publish_one_exact_result(tmp_path):
    repo, _advance, _remote, env = make_fixture(tmp_path)
    verified = repo / "android/app/build/verified"
    verified.mkdir(parents=True)
    (verified / "AutoMindAI-old-0.4.0-4.apk").write_bytes(b"old stale APK")
    (verified / "another-old.apk").write_bytes(b"another stale APK")

    first = run_builder(repo, env, APK_BUILD_MARKER="first")
    assert first.returncode == 0, first.stderr
    first_apks = sorted(verified.glob("AutoMindAI-*.apk"))
    assert len(first_apks) == 1
    assert "0.4.1+" in first_apks[0].name
    info = (verified / "BUILD-INFO.txt").read_text(encoding="utf-8")
    source_sha = git(repo, "rev-parse", "HEAD").stdout.strip()
    assert f"Source revision: {source_sha}" in info
    assert "version code base: origin/main commit count" in info.lower()
    assert "Unit tests: tests=3 failures=0 errors=0 skipped=0" in info
    assert "Lint: passed" in info
    first_digest = __import__("hashlib").sha256(first_apks[0].read_bytes()).hexdigest()
    assert f"SHA-256: {first_digest}" in info

    (verified / "AutoMindAI-stale-from-prior-run.apk").write_bytes(b"older build output")
    second = run_builder(repo, env, APK_BUILD_MARKER="second")
    assert second.returncode == 0, second.stderr
    second_apks = sorted(verified.glob("AutoMindAI-*.apk"))
    assert len(second_apks) == 1
    assert second_apks[0].name == first_apks[0].name
    assert b"marker=second" in second_apks[0].read_bytes()
    assert b"marker=first" not in second_apks[0].read_bytes()
    current = json.loads(
        (Path(env["AUTOMINDAI_ARTIFACT_REGISTRY_DIR"]) / "registry.json").read_text()
    )
    assert current["current"]["android:debug-apk"]
    current_id = current["current"]["android:debug-apk"]
    record = next(item for item in current["artifacts"] if item["id"] == current_id)
    assert record["validation"] == "passed"
    assert record["source_revision"] == source_sha


def test_refuses_publication_if_main_moves_during_gradle_build(tmp_path):
    repo, advance, _remote, env = make_fixture(tmp_path)
    result = run_builder(repo, env, ADVANCE_MAIN_REPO=advance)

    assert result.returncode == 2
    assert "not the current origin/main" in result.stderr
    verified = repo / "android/app/build/verified"
    assert not list(verified.glob("AutoMindAI-*.apk"))
    assert not (verified / "BUILD-INFO.txt").exists()
    assert not (Path(env["AUTOMINDAI_ARTIFACT_REGISTRY_DIR"]) / "registry.json").exists()


def test_builder_is_fail_closed_and_uses_exact_output_not_a_glob():
    source = (ROOT / "tools/build_android_verified.sh").read_text(encoding="utf-8")
    helper = (ROOT / "tools/verify_android_main_revision.sh").read_text(encoding="utf-8")
    assert "git fetch" in helper
    assert ":app:verifyDebugApkBuild" in source
    assert "--no-build-cache clean" in source
    gradle_task = source.index(":app:verifyDebugApkBuild")
    assert source.index('mkdir -p "$DEST_DIR"', gradle_task) > gradle_task
    assert "dump xmltree" in source
    assert '-c 4 "$SOURCE_APK"' in source
    assert '"$APKSIGNER" verify' in source
    assert 'ARTIFACT_NAME="AutoMindAI-' in source
    assert 'find "$ROOT"' not in source

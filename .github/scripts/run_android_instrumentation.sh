#!/usr/bin/env bash
# Keep Gradle execution and report verification in one shell process. The
# emulator-runner executes script lines in isolated shells, so state must not
# be stored in the workflow's multiline script.
set +e

# Preserve emulator diagnostics before android-emulator-runner tears down the
# device. The workflow uploads this directory even when the test step fails.
diagnostics_dir="${GITHUB_WORKSPACE:-$PWD}/android/build/ci-instrumentation-diagnostics"
mkdir -p "$diagnostics_dir"
capture_failure_diagnostics() {
  result=$?
  if [ "$result" -eq 0 ]; then
    return
  fi
  echo "Instrumentation command failed with exit code $result; capturing emulator diagnostics."
  {
    echo "timestamp_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "github_run_id=${GITHUB_RUN_ID:-unknown}"
    echo "github_run_attempt=${GITHUB_RUN_ATTEMPT:-unknown}"
    echo "github_sha=${GITHUB_SHA:-unknown}"
    echo "github_ref=${GITHUB_REF:-unknown}"
    echo "exit_code=$result"
  } > "$diagnostics_dir/run-metadata.txt"
  adb devices -l > "$diagnostics_dir/adb-devices.txt" 2>&1
  timeout 30 adb -e logcat -d -v threadtime > "$diagnostics_dir/logcat.txt" 2>&1
  timeout 30 adb -e shell getprop > "$diagnostics_dir/getprop.txt" 2>&1
  timeout 30 adb -e shell dumpsys activity > "$diagnostics_dir/dumpsys-activity.txt" 2>&1
  timeout 30 adb -e shell dumpsys package > "$diagnostics_dir/dumpsys-package.txt" 2>&1
  echo "Failure diagnostics saved to $diagnostics_dir"
}
trap capture_failure_diagnostics EXIT

# Recover the ADB transport if the hosted emulator is visible but offline.
# Wait for Android's boot-completed property before configuring the test device.
adb_ready=0
for attempt in $(seq 1 90); do
  device_state="$(adb devices 2>/dev/null | awk '$1 ~ /^emulator-/ {print $2; exit}')"
  if [ "$device_state" = "offline" ]; then
    adb reconnect offline >/dev/null 2>&1
  elif [ "$device_state" = "device" ]; then
    boot_completed="$(adb -e shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')"
    if [ "$boot_completed" = "1" ]; then
      adb_ready=1
      break
    fi
  else
    adb start-server >/dev/null 2>&1
  fi
  sleep 2
done

if [ "$adb_ready" -ne 1 ]; then
  echo "ERROR: Android emulator did not become ADB-ready after recovery attempts."
  adb devices -l
  exit 1
fi

# Do not mutate Android global package-verifier settings. On hosted Google
# APIs images the settings service can still be restarting after sys.boot_completed,
# and writes here have caused ADB Broken pipe failures before tests even start.
# Gradle installs the test APK through the normal emulator package manager path.

gradle --no-daemon :app:connectedDebugAndroidTest
gradle_status=$?

python3 ../.github/scripts/verify_android_instrumentation.py
report_status=$?

if [ "$gradle_status" -ne 0 ]; then
  exit "$gradle_status"
fi
exit "$report_status"

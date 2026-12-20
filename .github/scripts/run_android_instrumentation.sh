#!/usr/bin/env bash
# Keep Gradle execution and report verification in one shell process. The
# emulator-runner executes script lines in isolated shells, so state must not
# be stored in the workflow's multiline script.
set +e

# The hosted x86_64 emulator occasionally finishes booting while ADB still
# reports it as offline. Recover the ADB transport before starting Gradle;
# otherwise instrumentation fails without executing any tests.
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

gradle --no-daemon :app:connectedDebugAndroidTest
gradle_status=$?

python3 ../.github/scripts/verify_android_instrumentation.py
report_status=$?

if [ "$gradle_status" -ne 0 ]; then
  exit "$gradle_status"
fi
exit "$report_status"

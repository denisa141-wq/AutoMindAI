#!/usr/bin/env bash
# Keep Gradle execution and report verification in one shell process. The
# emulator-runner executes script lines in isolated shells, so state must not
# be stored in the workflow's multiline script.
set +e

gradle --no-daemon :app:connectedDebugAndroidTest
gradle_status=$?

python3 ../.github/scripts/verify_android_instrumentation.py
report_status=$?

if [ "$gradle_status" -ne 0 ]; then
  exit "$gradle_status"
fi
exit "$report_status"

#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT="$(mktemp -d "${TMPDIR:-/tmp}/automindai-ecu-inspector-classes.XXXXXX")"
trap 'rm -rf "$OUT"' EXIT
javac -Xlint:all -Werror -d "$OUT" \
  "$ROOT/overlay/android/app/src/main/java/com/automindai/ecu/EcuBinaryInspector.java" \
  "$ROOT/qa/ecu-inspector/verification/EcuBinaryInspectorSelfTest.java"
java -cp "$OUT" com.automindai.ecu.EcuBinaryInspectorSelfTest

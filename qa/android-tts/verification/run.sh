#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
OUT="$(mktemp -d "${TMPDIR:-/tmp}/automindai-tts-verification-classes.XXXXXX")"
trap 'rm -rf "$OUT"' EXIT
find "$ROOT/qa/android-tts/verification/stubs" -name '*.java' -print0 \
  | xargs -0 javac -Xlint:all -Werror -d "$OUT"
javac -Xlint:all -Werror -cp "$OUT" -d "$OUT" \
  "$ROOT/overlay/android/app/src/main/java/com/automindai/SpeechText.java" \
  "$ROOT/overlay/android/app/src/main/java/com/automindai/VoiceOutput.java" \
  "$ROOT/qa/android-tts/verification/SpeechTextSelfTest.java" \
  "$ROOT/qa/android-tts/verification/VoiceOutputSelfTest.java"
java -cp "$OUT" com.automindai.SpeechTextSelfTest
java -cp "$OUT" com.automindai.VoiceOutputSelfTest

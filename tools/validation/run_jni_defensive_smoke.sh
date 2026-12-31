#!/usr/bin/env bash
set -euo pipefail
if [[ $# -ne 1 ]]; then
  echo "Usage: $0 /absolute/path/to/libautomindai_native.so" >&2
  exit 2
fi
LIBRARY="$(realpath "$1")"
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
JAVA_SOURCE="$SCRIPT_DIR/jni/com/automindai/ai/EmbeddedLlamaRuntime.java"
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT
javac -d "$BUILD_DIR" "$JAVA_SOURCE"
java -cp "$BUILD_DIR" com.automindai.ai.EmbeddedLlamaRuntime "$LIBRARY"

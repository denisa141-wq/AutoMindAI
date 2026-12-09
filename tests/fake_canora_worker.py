import argparse
import json
import sys
import wave
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("--model-dir", required=True)
parser.add_argument("--onnx-model", required=True)
parser.add_argument("--output", required=True)
args = parser.parse_args()
request = json.load(sys.stdin)
if not request.get("text"):
    raise SystemExit(2)
with wave.open(str(Path(args.output)), "wb") as wav:
    wav.setnchannels(1)
    wav.setsampwidth(2)
    wav.setframerate(24000)
    wav.writeframes((b"\x00\x10") * 2400)

print(json.dumps({"ok": True, "phoneme_timings": [
    {"phoneme": "p", "offset_ms": 0, "duration_ms": 100}
]}))

#!/usr/bin/env python3
import argparse
import json
import struct
import wave
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("--model-dir", required=True)
parser.add_argument("--device", default="auto")
args = parser.parse_args()
model_dir = Path(args.model_dir)
counter = model_dir / "worker_start_count.txt"
count = int(counter.read_text(encoding="utf-8")) if counter.exists() else 0
counter.write_text(str(count + 1), encoding="utf-8")
print(json.dumps({"ready": True}), flush=True)

for line in __import__("sys").stdin:
    request = json.loads(line)
    if request.get("command") == "shutdown":
        break
    output = Path(request["output"])
    output.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(output), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(24_000)
        wav.writeframes(struct.pack("<6h", 0, 1000, -1000, 500, -500, 0))
    response = {
        "ok": True,
        "sample_rate": 24000,
        "channels": 1,
        "phoneme_timings": [
            {"phoneme": "p", "offset_ms": 0, "duration_ms": 40},
            {"phoneme": "a", "offset_ms": 40, "duration_ms": 60},
        ],
    }
    print(json.dumps(response), flush=True)

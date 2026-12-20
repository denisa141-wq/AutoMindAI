"""Explicit-consent recorder. The gateway additionally disables capture by default."""
from pathlib import Path
import json, os, time, uuid
from training_engine.data.privacy import redact_basic_pii

def _atomic_json(path: Path, payload: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_name(f".{path.name}.{uuid.uuid4().hex}.tmp")
    try:
        with temp.open("x", encoding="utf-8") as stream:
            json.dump(payload, stream, ensure_ascii=False, allow_nan=False)
            stream.flush(); os.fsync(stream.fileno())
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)

class ConversationRecorder:
    def __init__(self, root: Path):
        self.root = Path(root)
        self.root.mkdir(parents=True, exist_ok=True)

    def record(self, user_input: str, assistant_output: str, feedback=None,
               system_prompt: str = "", consent: bool = False) -> str:
        if consent is not True:
            raise PermissionError("explicit consent is required")
        if feedback not in (None, "good", "bad"):
            raise ValueError("feedback must be good, bad or None")
        if not user_input.strip() or not assistant_output.strip():
            raise ValueError("input and output must not be empty")
        record_id = uuid.uuid4().hex
        _atomic_json(self.root / f"{record_id}.json", {
            "id": record_id, "ts": time.time(), "consent": True,
            "system_prompt": redact_basic_pii(system_prompt),
            "user_input": redact_basic_pii(user_input),
            "assistant_output": redact_basic_pii(assistant_output),
            "feedback": feedback,
        })
        return record_id

    def record_edit(self, original: str, edited: str, prompt: str,
                    consent: bool = False) -> str:
        if consent is not True:
            raise PermissionError("explicit consent is required")
        if not all(isinstance(value, str) and value.strip()
                   for value in (original, edited, prompt)):
            raise ValueError("prompt, original and edited text are required")
        record_id = uuid.uuid4().hex
        _atomic_json(self.root / f"dpo_{record_id}.json", {
            "id": record_id, "ts": time.time(), "consent": True,
            "prompt": redact_basic_pii(prompt),
            "chosen": redact_basic_pii(edited),
            "rejected": redact_basic_pii(original),
        })
        return record_id

"""Export a trained PEFT LoRA adapter to the GGUF format consumed by Android llama.cpp."""
from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

MAX_ANDROID_ADAPTER_BYTES = 1024 * 1024 * 1024
DEFAULT_EXPORT_TIMEOUT_SECONDS = 3600


def export_lora_adapter(adapter_dir: Path, base_model: str) -> dict:
    """Create adapter.gguf next to the PEFT weights and return its integrity metadata.

    The converter is the version pinned in this repository's third_party/llama.cpp
    tree. No shell is involved; model IDs and paths are passed as distinct argv items.
    """
    adapter_source = Path(adapter_dir).expanduser()
    if adapter_source.is_symlink() or not adapter_source.is_dir():
        raise ValueError("adapter_dir must be an existing non-symlink directory")
    adapter_dir = adapter_source.resolve()
    if not isinstance(base_model, str) or not base_model.strip():
        raise ValueError("base_model is required for GGUF LoRA export")

    root = Path(__file__).resolve().parents[1]
    converter = root / "third_party" / "llama.cpp" / "convert_lora_to_gguf.py"
    if not converter.is_file():
        raise RuntimeError("pinned llama.cpp LoRA converter is missing from this checkout")

    output = adapter_dir / "adapter.gguf"
    if output.exists() or output.is_symlink():
        raise FileExistsError("refusing to overwrite an existing Android adapter export")

    base_path = Path(base_model).expanduser()
    base_args = ["--base", str(base_path.resolve())] if base_path.is_dir() else [
        "--base-model-id", base_model.strip()
    ]
    command = [
        sys.executable, str(converter),
        "--outfile", str(output),
        "--outtype", "f16",
        *base_args,
        str(adapter_dir),
    ]
    timeout = int(os.environ.get(
        "AUTOMINDAI_LORA_EXPORT_TIMEOUT_SECONDS",
        str(DEFAULT_EXPORT_TIMEOUT_SECONDS),
    ))
    if not 60 <= timeout <= 24 * 60 * 60:
        raise ValueError("AUTOMINDAI_LORA_EXPORT_TIMEOUT_SECONDS must be between 60 and 86400")

    result = subprocess.run(
        command,
        cwd=str(root),
        check=False,
        capture_output=True,
        text=True,
        timeout=timeout,
    )
    if result.returncode != 0:
        detail = (result.stderr or result.stdout or "converter exited unsuccessfully").strip()
        raise RuntimeError("GGUF LoRA export failed: " + detail[-1200:])
    if output.is_symlink() or not output.is_file():
        raise RuntimeError("GGUF LoRA converter did not create a regular output file")
    size = output.stat().st_size
    if size < 4 or size > MAX_ANDROID_ADAPTER_BYTES:
        output.unlink(missing_ok=True)
        raise RuntimeError("GGUF LoRA export size is outside the Android-supported limit")
    with output.open("rb") as stream:
        if stream.read(4) != b"GGUF":
            output.unlink(missing_ok=True)
            raise RuntimeError("GGUF LoRA export has an invalid container header")

    digest = hashlib.sha256()
    with output.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    metadata = {
        "file": "adapter.gguf",
        "format": "gguf-lora",
        "size_bytes": size,
        "sha256": digest.hexdigest(),
        "base_model": base_model.strip(),
    }
    # This sidecar is included in CheckpointManager's immutable file manifest,
    # so the Android base-model identity is covered by the owner's signature too.
    sidecar = adapter_dir / "android_adapter.json"
    if sidecar.exists() or sidecar.is_symlink():
        raise FileExistsError("refusing to overwrite Android adapter metadata")
    temporary = adapter_dir / ".android_adapter.json.tmp"
    try:
        with temporary.open("w", encoding="utf-8") as stream:
            stream.write(json.dumps(metadata, ensure_ascii=False, sort_keys=True))
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, sidecar)
    finally:
        temporary.unlink(missing_ok=True)
    return metadata

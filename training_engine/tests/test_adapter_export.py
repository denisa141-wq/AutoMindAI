from __future__ import annotations

import hashlib
import json
from pathlib import Path
import subprocess

import pytest

from training_engine.adapter_export import export_lora_adapter


def test_export_uses_pinned_converter_and_emits_verified_metadata(tmp_path, monkeypatch):
    adapter = tmp_path / "adapter"
    adapter.mkdir()
    (adapter / "adapter_config.json").write_text("{}", encoding="utf-8")
    (adapter / "adapter_model.safetensors").write_bytes(b"fake-peft-payload")
    converter = Path(__file__).resolve().parents[2] / "third_party/llama.cpp/convert_lora_to_gguf.py"
    assert converter.is_file()
    expected = b"GGUF" + b"test-adapter"

    def fake_run(command, **kwargs):
        assert command[1] == str(converter)
        assert command[command.index("--outtype") + 1] == "f16"
        assert "--base-model-id" in command
        assert command[-1] == str(adapter.resolve())
        assert kwargs["check"] is False
        (adapter / "adapter.gguf").write_bytes(expected)
        return subprocess.CompletedProcess(command, 0, stdout="", stderr="")

    monkeypatch.setattr(subprocess, "run", fake_run)
    result = export_lora_adapter(adapter, "Qwen/Qwen3-0.6B")
    assert result == {
        "file": "adapter.gguf",
        "format": "gguf-lora",
        "size_bytes": len(expected),
        "sha256": hashlib.sha256(expected).hexdigest(),
        "base_model": "Qwen/Qwen3-0.6B",
    }
    sidecar = json.loads((adapter / "android_adapter.json").read_text(encoding="utf-8"))
    assert sidecar == result


def test_export_rejects_existing_output_before_running_converter(tmp_path, monkeypatch):
    adapter = tmp_path / "adapter"
    adapter.mkdir()
    (adapter / "adapter.gguf").write_bytes(b"GGUFalready")
    monkeypatch.setattr(subprocess, "run", lambda *args, **kwargs: pytest.fail("converter must not run"))
    with pytest.raises(FileExistsError, match="overwrite"):
        export_lora_adapter(adapter, "Qwen/Qwen3-0.6B")


def test_export_rejects_converter_failure_and_does_not_register_output(tmp_path, monkeypatch):
    adapter = tmp_path / "adapter"
    adapter.mkdir()

    def fake_run(command, **kwargs):
        return subprocess.CompletedProcess(command, 2, stdout="", stderr="conversion exploded")

    monkeypatch.setattr(subprocess, "run", fake_run)
    with pytest.raises(RuntimeError, match="conversion exploded"):
        export_lora_adapter(adapter, "Qwen/Qwen3-0.6B")
    assert not (adapter / "adapter.gguf").exists()

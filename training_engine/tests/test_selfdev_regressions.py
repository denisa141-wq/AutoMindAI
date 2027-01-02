import importlib, json, threading
from pathlib import Path
import pytest
from filelock import Timeout

from training_engine.approval import generate_keys, sign
from training_engine.data.builder import validate_synthetic_manifest
from training_engine.data.curation import build_from_experience
from training_engine.data.privacy import redact_basic_pii
from training_engine.data.recorder import ConversationRecorder
from training_engine.registry.checkpoint_manager import CheckpointManager


def test_training_lock_excludes_second_job_in_same_process(tmp_path, monkeypatch):
    monkeypatch.setenv("AUTOMINDAI_TRAINING_ROOT", str(tmp_path))
    import training_engine.gateway.app as gateway
    lock = gateway._ExclusiveLock(str(tmp_path / "l"))
    lock.acquire()
    refused = []
    def second():
        try:
            lock.acquire()
        except Timeout:
            refused.append(True)
    thread = threading.Thread(target=second); thread.start(); thread.join()
    assert refused == [True]
    lock.release(); lock.acquire(); lock.release()


def test_signature_cannot_be_replayed_and_base_can_be_restored(tmp_path):
    generate_keys(tmp_path / "k", tmp_path / "p", b"x")
    adapter = tmp_path / "a"; adapter.mkdir(); (adapter / "w").write_text("1")
    manager = CheckpointManager(tmp_path / "reg", tmp_path / "p")
    first, second = manager.register(adapter, {}, "b"), manager.register(adapter, {}, "b")
    def approve(version, action="activate"):
        return sign(tmp_path / "k", b"x", manager.approval_request(version, action))
    old = approve(first); manager.activate(first, old)
    manager.activate(second, approve(second))
    with pytest.raises(PermissionError):
        manager.activate(first, old)
    assert manager.active_path().endswith(second)
    manager.deactivate(approve("base", "deactivate"))
    assert manager.active_path() is None
    with pytest.raises(PermissionError):
        manager.activate(first, old)


def test_dates_survive_and_secrets_are_removed():
    assert redact_basic_pii("release 2027-01-02") == "release 2027-01-02"
    assert "ghp_" not in redact_basic_pii("token ghp_" + "a" * 36)
    assert "qwerty" not in redact_basic_pii("пароль: qwerty123")
    assert redact_basic_pii("+371 26123456") == "[PHONE]"


def test_feedback_becomes_datasets_only_with_opt_in(tmp_path, monkeypatch):
    recorder = ConversationRecorder(tmp_path / "exp")
    recorder.record("вопрос", "ответ", "good", consent=True)
    recorder.record("другой", "плохой ответ", "bad", consent=True)
    recorder.record_edit("было", "стало", "исправь", consent=True)
    assert build_from_experience(tmp_path / "exp", tmp_path / "ds") == {"sft_records": 1, "dpo_records": 1}
    monkeypatch.delenv("AUTOMINDAI_ALLOW_CONSENTED_DATA", raising=False)
    with pytest.raises(ValueError):
        validate_synthetic_manifest(tmp_path / "ds" / "feedback_sft.jsonl")
    monkeypatch.setenv("AUTOMINDAI_ALLOW_CONSENTED_DATA", "1")
    validate_synthetic_manifest(tmp_path / "ds" / "feedback_sft.jsonl")
    validate_synthetic_manifest(tmp_path / "ds" / "feedback_dpo.jsonl", "dpo")


def test_dpo_prompt_boundary_is_stable_for_bpe_append():
    from training_engine.trainers.dpo_trainer import _ensure_prompt_completion_boundary
    assert _ensure_prompt_completion_boundary("question") == "question\n"
    assert _ensure_prompt_completion_boundary("question ") == "question "
    assert _ensure_prompt_completion_boundary("question\n") == "question\n"
    with pytest.raises(ValueError, match="non-empty"):
        _ensure_prompt_completion_boundary(" ")


def test_approval_sequence_survives_active_pointer_removal(tmp_path):
    generate_keys(tmp_path / "k", tmp_path / "p", b"x")
    adapter = tmp_path / "adapter"
    adapter.mkdir()
    (adapter / "weights.safetensors").write_bytes(b"candidate")
    manager = CheckpointManager(tmp_path / "registry", tmp_path / "p")
    version = manager.register(adapter, {}, "local-qwen")
    first_payload = manager.approval_request(version)
    first_signature = sign(tmp_path / "k", b"x", first_payload)
    manager.activate(version, first_signature)

    # The independent counter survives deletion of the active pointer; it does
    # not restart at sequence 1 and therefore refuses the old approval.
    (tmp_path / "registry" / "active.json").unlink()
    with pytest.raises(RuntimeError, match="active checkpoint pointer is missing"):
        manager.active_path()
    with pytest.raises(RuntimeError, match="active checkpoint pointer is missing"):
        manager.approval_request(version)
    with pytest.raises(RuntimeError, match="active checkpoint pointer is missing"):
        manager.activate(version, first_signature)


def test_approval_sequence_state_missing_fails_closed(tmp_path):
    manager = CheckpointManager(tmp_path / "registry")
    (tmp_path / "registry" / "approval-sequence.json").unlink()
    with pytest.raises(RuntimeError, match="sequence state is missing"):
        CheckpointManager(tmp_path / "registry")


def test_missing_approval_marker_recovers_without_resetting_replay_counter(tmp_path):
    generate_keys(tmp_path / "private.pem", tmp_path / "public.pem", b"recovery-test")
    adapter = tmp_path / "adapter"
    adapter.mkdir()
    (adapter / "weights.safetensors").write_bytes(b"candidate")
    root = tmp_path / "registry"
    manager = CheckpointManager(root, tmp_path / "public.pem")
    version = manager.register(adapter, {}, "local-qwen")
    old_payload = manager.approval_request(version)
    old_signature = sign(tmp_path / "private.pem", b"recovery-test", old_payload)
    manager.activate(version, old_signature)

    (root / ".approval-sequence.initialized").unlink()
    recovered = CheckpointManager(root, tmp_path / "public.pem")

    assert (root / ".approval-sequence.initialized").is_file()
    assert json.loads((root / "approval-sequence.json").read_text())['sequence'] == 1
    assert recovered.approval_request(version) != old_payload
    with pytest.raises(PermissionError):
        recovered.activate(version, old_signature)

def test_removing_all_approval_state_fails_closed_for_non_empty_registry(tmp_path):
    import pytest
    from training_engine.registry.checkpoint_manager import CheckpointManager
    from training_engine.approval import generate_keys, sign

    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    password = b"all-state-deletion-test"
    generate_keys(private_key, public_key, password)
    adapter = tmp_path / "adapter"
    adapter.mkdir()
    (adapter / "adapter_model.safetensors").write_bytes(b"candidate adapter")

    root = tmp_path / "registry"
    manager = CheckpointManager(root, public_key)
    version = manager.register(adapter, {"loss": 0.1}, "local-test-model")
    payload = manager.approval_request(version)
    stale_signature = sign(private_key, password, payload)
    assert stale_signature

    # Deleting active.json, the durable sequence and its marker together must
    # not let initialization reset the counter while registered candidates exist.
    for state_file in (
        root / "active.json",
        root / "approval-sequence.json",
        root / ".approval-sequence.initialized",
    ):
        state_file.unlink(missing_ok=True)

    with pytest.raises(RuntimeError, match="non-empty registry"):
        CheckpointManager(root, public_key)

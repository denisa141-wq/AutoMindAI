from __future__ import annotations

import json
import hashlib
from pathlib import Path
import pytest

from training_engine.data.privacy import redact_basic_pii
from training_engine.data.builder import DatasetBuilder, DatasetValidator
from training_engine.data.dpo_builder import DPOBuilder
from training_engine.data.recorder import TrajectoryRecorder
from training_engine.data.splitter import split_jsonl
from training_engine.data.synthetic_import import import_synthetic_jsonl, build_synthetic_dpo_fixture
from training_engine.data.builder import validate_synthetic_manifest
from training_engine.registry.checkpoint_manager import CheckpointManager


def test_privacy_redacts_email_phone_vin_and_secret():
    value = redact_basic_pii("mail test@example.org phone +1 555 123 4567 VIN 1HGCM82633A004352 api_key=abc123")
    assert "[EMAIL]" in value and "[PHONE]" in value and "[VIN]" in value
    assert "abc123" not in value


def test_dataset_builder_and_validator(tmp_path):
    path = DatasetBuilder(tmp_path / "datasets").build_from_conversations([{
        "id": "c1", "consent": True, "feedback": "good", "system_prompt": "s",
        "user_input": "question test@example.org", "assistant_output": "answer"
    }])
    assert DatasetValidator.validate(path)["lines"] == 1
    row = json.loads(path.read_text(encoding="utf-8"))
    assert row["conversation_id"] != "c1" and len(row["conversation_id"]) == 32 and "[EMAIL]" in row["input"]


def test_dataset_builder_ignores_unconsented_rows(tmp_path):
    with pytest.raises(ValueError, match="dataset is empty"):
        DatasetBuilder(tmp_path).build_from_conversations([{
            "consent": False, "user_input": "q", "assistant_output": "a"
        }])


def test_dataset_validator_rejects_unknown_fields_and_symlinks(tmp_path):
    path = tmp_path / "bad.jsonl"
    path.write_text(json.dumps({"instruction": "", "input": "q", "output": "a", "raw_audio": "x"}) + "\n")
    with pytest.raises(ValueError, match="unknown"):
        DatasetValidator.validate(path)
    link = tmp_path / "link.jsonl"
    link.symlink_to(path)
    with pytest.raises(ValueError, match="regular non-symlink"):
        DatasetValidator.validate(link)


def test_dpo_builder_round_trip_and_rejects_bad_pairs(tmp_path):
    path = DPOBuilder(tmp_path).build([{"prompt":"q", "chosen":"yes", "rejected":"no"}])
    assert DPOBuilder.validate(path) == 1
    with pytest.raises(ValueError):
        DPOBuilder(tmp_path).build([{"prompt":"q", "chosen":"", "rejected":"no"}], "bad.jsonl")


def test_dataset_builders_preserve_existing_data_when_manifest_is_symlink(tmp_path):
    outside = tmp_path / "outside-manifest.json"
    outside.write_text('{"do_not_overwrite": true}', encoding="utf-8")

    sft_dir = tmp_path / "sft"
    sft_dir.mkdir()
    sft_target = sft_dir / "train.jsonl"
    sft_target.write_text("previous-sft-data\n", encoding="utf-8")
    Path(str(sft_target) + ".manifest.json").symlink_to(outside)
    with pytest.raises(ValueError, match="manifest symlink"):
        DatasetBuilder(sft_dir).build_from_conversations([{
            "consent": True, "user_input": "question", "assistant_output": "answer"
        }])
    assert sft_target.read_text(encoding="utf-8") == "previous-sft-data\n"

    dpo_dir = tmp_path / "dpo"
    dpo_dir.mkdir()
    dpo_target = dpo_dir / "dpo.jsonl"
    dpo_target.write_text("previous-dpo-data\n", encoding="utf-8")
    Path(str(dpo_target) + ".manifest.json").symlink_to(outside)
    with pytest.raises(ValueError, match="manifest symlink"):
        DPOBuilder(dpo_dir).build([{
            "prompt": "q", "chosen": "good", "rejected": "bad"
        }])
    assert dpo_target.read_text(encoding="utf-8") == "previous-dpo-data\n"


def test_dpo_builder_rejects_identical_preferences_in_build_and_validation(tmp_path):
    builder = DPOBuilder(tmp_path)
    with pytest.raises(ValueError, match="must differ"):
        builder.build([{"prompt":"q", "chosen":"same", "rejected":"same"}], "identical.jsonl")

    path = tmp_path / "identical-existing.jsonl"
    path.write_text(json.dumps({
        "prompt":"q", "chosen":"same", "rejected":"same"
    }) + "\n", encoding="utf-8")
    with pytest.raises(ValueError, match="must differ"):
        DPOBuilder.validate(path)


def test_qwen_loader_rejects_invalid_model_and_lora_parameters():
    from training_engine.trainers.qwen_loader import QwenLoader
    for model_id in ("", None):
        with pytest.raises(ValueError, match="model_id"):
            QwenLoader(model_id)
    for rank in (0, 257, True, 16.0):
        with pytest.raises(ValueError, match="lora_r"):
            QwenLoader("local-model", lora_r=rank)
    with pytest.raises(ValueError, match="use_qlora"):
        QwenLoader("local-model", use_qlora=1)


def test_sft_trainer_rejects_invalid_parameter_types_before_loading_dependencies(tmp_path):
    from training_engine.trainers.sft_trainer import train_lora
    invalid = [
        {"epochs": True}, {"max_length": 128.0}, {"batch_size": False},
        {"grad_accum": "4"}, {"lora_r": 0}, {"use_qlora": 1},
        {"lr": True}, {"lr": float("nan")},
    ]
    for kwargs in invalid:
        with pytest.raises(ValueError):
            train_lora(tmp_path / "missing.jsonl", tmp_path / "out", **kwargs)




def test_continuous_learning_passes_structured_holdout_rows(monkeypatch, tmp_path):
    import training_engine.continuous_learning as learning

    training = tmp_path / "training.jsonl"
    holdout = tmp_path / "holdout.jsonl"
    training.write_text(json.dumps({
        "instruction": "system", "input": "training question", "output": "training answer"
    }) + "\n", encoding="utf-8")
    holdout.write_text(json.dumps({
        "instruction": "system", "input": "held-out question", "output": "held-out answer"
    }) + "\n", encoding="utf-8")

    monkeypatch.setattr(learning, "validate_synthetic_manifest", lambda *args: None)
    observed = []

    def fake_evaluate(model_id, adapter_path, rows):
        assert rows and all(isinstance(row, dict) for row in rows)
        assert all({"instruction", "input", "output"} <= row.keys() for row in rows)
        observed.append((adapter_path, rows))
        return 1.0 if adapter_path is None else 0.9

    adapter = tmp_path / "candidate"
    adapter.mkdir()
    (adapter / "adapter_config.json").write_text("{}", encoding="utf-8")
    monkeypatch.setattr(learning, "evaluate", fake_evaluate)
    monkeypatch.setattr(learning, "train_lora", lambda *args: str(adapter))

    class FakeRegistry:
        def __init__(self, root):
            self.root = root

        def register(self, adapter_path, metrics, base_model):
            assert adapter_path == adapter
            assert metrics["holdout_loss_before"] == 1.0
            assert metrics["holdout_loss_after"] == 0.9
            return "candidate-version"

    monkeypatch.setattr(learning, "CheckpointManager", FakeRegistry)
    result = learning.run_cycle(training, holdout, "local-model", tmp_path / "registry", tmp_path / "out")
    assert result == "candidate-version"
    assert len(observed) == 2
    assert observed[0][1][0]["input"] == "held-out question"




def test_continuous_learning_rejects_invalid_options_before_evaluation(monkeypatch, tmp_path):
    import training_engine.continuous_learning as learning

    training = tmp_path / "training.jsonl"
    holdout = tmp_path / "holdout.jsonl"
    for path, question in ((training, "train"), (holdout, "holdout")):
        path.write_text(json.dumps({
            "instruction": "system", "input": question, "output": question + " answer"
        }) + "\n", encoding="utf-8")
        manifest = {
            "schema_version": 1, "dataset_type": "sft", "classification": "synthetic",
            "source": "agent_lightning_trajectory_export",
            "dataset_sha256": __import__("hashlib").sha256(path.read_bytes()).hexdigest(),
            "record_count": 1,
        }
        Path(str(path) + ".manifest.json").write_text(json.dumps(manifest), encoding="utf-8")

    monkeypatch.setattr(learning, "evaluate", lambda *args: pytest.fail("evaluation must not start"))
    monkeypatch.setattr(learning, "train_lora", lambda *args: pytest.fail("training must not start"))
    invalid = [
        ({"use_qlora": 1}, "use_qlora"),
        ({"model_id": ""}, "model_id"),
        ({"model_id": None}, "model_id"),
        ({"max_regression": True}, "max_regression"),
        ({"max_regression": "0.1"}, "max_regression"),
        ({"max_regression": float("nan")}, "max_regression"),
        ({"max_regression": 1.1}, "max_regression"),
    ]
    for invalid_kwargs, message in invalid:
        call_kwargs = {
            "training_file": training,
            "holdout_file": holdout,
            "model_id": "local-model",
            "registry": tmp_path / "registry",
            "output": tmp_path / "out",
        }
        call_kwargs.update(invalid_kwargs)
        with pytest.raises(ValueError, match=message):
            learning.run_cycle(**call_kwargs)



def test_dpo_trainer_rejects_invalid_parameters_before_ml_imports(tmp_path):
    from training_engine.trainers.dpo_trainer import train_dpo

    invalid = [
        ({"use_qlora": 1}, "use_qlora"),
        ({"model_id": ""}, "model_id"),
        ({"model_id": None}, "model_id"),
        ({"beta": True}, "DPO beta"),
        ({"beta": 0}, "DPO beta"),
        ({"beta": float("nan")}, "DPO beta"),
        ({"beta": float("inf")}, "DPO beta"),
        ({"lr": True}, "DPO learning rate"),
        ({"lr": 0}, "DPO learning rate"),
        ({"lr": float("nan")}, "DPO learning rate"),
        ({"lr": 0.02}, "DPO learning rate"),
        ({"epochs": True}, "DPO epochs"),
        ({"epochs": 0}, "DPO epochs"),
        ({"lora_r": True}, "DPO LoRA rank"),
        ({"lora_r": 257}, "DPO LoRA rank"),
    ]
    for kwargs, message in invalid:
        with pytest.raises(ValueError, match=message):
            train_dpo(tmp_path / "missing.jsonl", tmp_path / "out", **kwargs)



def test_checkpoint_register_is_candidate_and_requires_signed_owner_approval(tmp_path):
    from training_engine.approval import generate_keys, sign

    source = tmp_path / "adapter"
    source.mkdir()
    (source / "adapter_config.json").write_text('{"r":16}', encoding="utf-8")
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    password = b"test-only-password"
    generate_keys(private_key, public_key, password)

    manager = CheckpointManager(tmp_path / "registry", approval_public_key=public_key)
    version = manager.register(source, {"loss": 0.4}, "Qwen/Qwen2.5-0.5B-Instruct")
    assert manager.list_versions() == [version]
    assert manager.active_path() is None

    with pytest.raises(PermissionError):
        manager.activate(version, "not-a-valid-signature")

    activation_signature = sign(private_key, password, manager.approval_request(version, "activate"))
    active = manager.activate(version, activation_signature)
    assert active.endswith(version)

    with pytest.raises(PermissionError):
        manager.rollback(version, activation_signature)

    rollback_signature = sign(private_key, password, manager.approval_request(version, "rollback"))
    assert manager.rollback(version, rollback_signature).endswith(version)

    unconfigured = CheckpointManager(tmp_path / "unconfigured-registry")
    with pytest.raises(PermissionError, match="public key is not configured"):
        unconfigured.activate(version, activation_signature)

    tampered_version = manager.register(source, {"loss": 0.3}, "Qwen/Qwen2.5-0.5B-Instruct")
    tampered_signature = sign(
        private_key, password, manager.approval_request(tampered_version, "activate")
    )
    candidate = tmp_path / "registry" / tampered_version
    (candidate / "adapter_config.json").write_text('{"r":32}', encoding="utf-8")
    (candidate / "manifest.sha256.json").write_text(
        json.dumps(manager._manifest(candidate), sort_keys=True), encoding="utf-8"
    )
    with pytest.raises(PermissionError, match="exact checkpoint"):
        manager.activate(tampered_version, tampered_signature)


def test_checkpoint_detects_tampering_and_symlinks(tmp_path):
    from training_engine.approval import generate_keys

    source = tmp_path / "adapter"
    source.mkdir()
    artifact = source / "weights.safetensors"
    artifact.write_bytes(b"synthetic test artifact")
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    generate_keys(private_key, public_key, b"test-only-password")
    manager = CheckpointManager(tmp_path / "registry", approval_public_key=public_key)
    version = manager.register(source, {"metric": 1.0}, "local-test-model")
    candidate = tmp_path / "registry" / version
    artifact_copy = candidate / "weights.safetensors"
    artifact_copy.write_bytes(b"modified")
    with pytest.raises(RuntimeError, match="integrity"):
        manager.activate(version, "invalid-signature")

    linked = tmp_path / "adapter-linked"
    linked.mkdir()
    outside = tmp_path / "outside.txt"
    outside.write_text("not copied", encoding="utf-8")
    (linked / "link.txt").symlink_to(outside)
    with pytest.raises(ValueError, match="symlink"):
        manager.register(linked, {}, "local-test-model")


def test_registry_rejects_path_traversal(tmp_path):
    from training_engine.approval import generate_keys

    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    generate_keys(private_key, public_key, b"test-only-password")
    manager = CheckpointManager(tmp_path / "registry", approval_public_key=public_key)
    with pytest.raises(ValueError, match="invalid checkpoint"):
        manager.activate("../outside", "invalid-signature")


def test_gateway_health_and_capture_default_off(monkeypatch, tmp_path):
    monkeypatch.setenv("AUTOMINDAI_TRAINING_ROOT", str(tmp_path / "service"))
    monkeypatch.delenv("AUTOMINDAI_ENABLE_CONVERSATION_CAPTURE", raising=False)
    from fastapi.testclient import TestClient
    from training_engine.gateway.app import app
    with TestClient(app, client=("127.0.0.1", 12345)) as client:
        assert client.get("/health").status_code == 200
        response = client.post("/record", json={
            "user_input": "q", "assistant_output": "a", "consent": True
        })
        assert response.status_code == 403
        assert "disabled" in response.json()["detail"]


def test_gateway_rejects_dataset_outside_root(monkeypatch, tmp_path):
    from fastapi.testclient import TestClient
    import training_engine.gateway.app as gateway
    datasets = tmp_path / "datasets"
    datasets.mkdir()
    outside = tmp_path / "outside.jsonl"
    outside.write_text('{"instruction":"","input":"q","output":"a"}\n', encoding="utf-8")
    monkeypatch.setattr(gateway, "DATASETS", datasets)
    with TestClient(gateway.app, client=("127.0.0.1", 12345)) as client:
        response = client.post("/train", json={
            "mode": "sft", "dataset_path": str(outside), "use_qlora": False
        })
        assert response.status_code == 400




def test_gateway_owner_signature_routes_use_configured_public_key(monkeypatch, tmp_path):
    import base64
    from fastapi.testclient import TestClient
    from training_engine.approval import generate_keys, sign
    import training_engine.gateway.app as gateway

    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    password = b"test-only-password"
    generate_keys(private_key, public_key, password)

    adapter = tmp_path / "adapter"
    adapter.mkdir()
    (adapter / "adapter_config.json").write_text('{"r":16}', encoding="utf-8")
    adapter_bytes = b"GGUF" + b"approved-test-lora"
    adapter_info = {
        "file": "adapter.gguf",
        "format": "gguf-lora",
        "size_bytes": len(adapter_bytes),
        "sha256": hashlib.sha256(adapter_bytes).hexdigest(),
        "base_model": "Qwen/Qwen3-0.6B",
    }
    (adapter / "adapter.gguf").write_bytes(adapter_bytes)
    (adapter / "android_adapter.json").write_text(json.dumps(adapter_info), encoding="utf-8")
    registry = tmp_path / "registry"
    version = CheckpointManager(registry).register(
        adapter, {"loss": 0.4, "android_adapter": adapter_info}, "local-test-model"
    )

    monkeypatch.setattr(gateway, "REGISTRY", registry)
    monkeypatch.setenv("AUTOMINDAI_OWNER_APPROVAL_PUBLIC_KEY", str(public_key))
    monkeypatch.delenv("AUTOMINDAI_API_KEY", raising=False)

    with TestClient(gateway.app, client=("127.0.0.1", 12345)) as client:
        request = client.get(f"/registry/{version}/approval-request?action=activate")
        assert request.status_code == 200
        payload = base64.b64decode(request.json()["payload"], validate=True)
        signature = sign(private_key, password, payload)

        activated = client.post("/registry/activate", json={
            "version": version, "signature": signature
        })
        assert activated.status_code == 200
        assert activated.json()["version"] == version

        active_adapter = client.get("/registry/active/adapter")
        assert active_adapter.status_code == 200
        assert active_adapter.json()["active"] is True
        assert active_adapter.json()["version"] == version
        assert active_adapter.json()["sha256"] == hashlib.sha256(adapter_bytes).hexdigest()
        assert active_adapter.json()["download_path"] == "/registry/active/adapter.gguf"
        adapter_download = client.get(active_adapter.json()["download_path"])
        assert adapter_download.status_code == 200
        assert adapter_download.content == adapter_bytes
        assert adapter_download.headers["x-adapter-sha256"] == hashlib.sha256(adapter_bytes).hexdigest()

        wrong_action = client.post("/registry/rollback", json={
            "version": version, "signature": signature
        })
        assert wrong_action.status_code == 403

        rollback_request = client.get(f"/registry/{version}/approval-request?action=rollback")
        rollback_payload = base64.b64decode(rollback_request.json()["payload"], validate=True)
        rollback_signature = sign(private_key, password, rollback_payload)
        rolled_back = client.post("/registry/rollback", json={
            "version": version, "signature": rollback_signature
        })
        assert rolled_back.status_code == 200


def test_gateway_disables_activation_without_owner_public_key(monkeypatch, tmp_path):
    from fastapi.testclient import TestClient
    import training_engine.gateway.app as gateway

    monkeypatch.setattr(gateway, "REGISTRY", tmp_path / "registry")
    monkeypatch.delenv("AUTOMINDAI_OWNER_APPROVAL_PUBLIC_KEY", raising=False)
    monkeypatch.delenv("AUTOMINDAI_API_KEY", raising=False)
    with TestClient(gateway.app, client=("127.0.0.1", 12345)) as client:
        response = client.post("/registry/activate", json={
            "version": "v20261224_000000_deadbeef", "signature": "not-a-signature"
        })
        assert response.status_code == 503
        assert "public key is not configured" in response.json()["detail"]


def test_dataset_validator_rejects_sensitive_text(tmp_path):
    path = tmp_path / "sensitive.jsonl"
    path.write_text(json.dumps({
        "instruction": "", "input": "VIN 1HGCM82633A004352", "output": "answer"
    }) + "\n", encoding="utf-8")
    with pytest.raises(ValueError, match="PII or secret"):
        DatasetValidator.validate(path)


def test_builder_uses_opaque_conversation_groups(tmp_path):
    path = DatasetBuilder(tmp_path).build_from_conversations([
        {"id":"private-user-id", "consent":True, "user_input":"q1", "assistant_output":"a1"},
        {"id":"private-user-id", "consent":True, "user_input":"q2", "assistant_output":"a2"},
    ])
    rows = [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines()]
    assert rows[0]["conversation_id"] == rows[1]["conversation_id"]
    assert rows[0]["conversation_id"] != "private-user-id"


def test_trajectory_recorder_requires_consent_and_saves(tmp_path):
    recorder = TrajectoryRecorder(tmp_path / "trajectories")
    with pytest.raises(PermissionError):
        recorder.start()
    trajectory = recorder.start(consent=True)
    recorder.add_turn(trajectory, "question", "answer", tools_used=["search", "../secret"])
    path = recorder.save(trajectory)
    saved = json.loads(path.read_text(encoding="utf-8"))
    assert saved["consent"] is True
    assert saved["turns"][0]["tools_used"] == ["search"]


def test_splitter_keeps_groups_together_and_three_splits_nonempty(tmp_path):
    import sys
    root = Path(__file__).resolve().parents[2]
    sys.path.insert(0, str(root / "tools" / "learning" / "agent_lightning"))
    from synthetic_trajectory_factory import write_synthetic_dataset
    source_jsonl = tmp_path / "source.jsonl"
    write_synthetic_dataset(source_jsonl, 6, start_index=30000)
    source = import_synthetic_jsonl(source_jsonl, tmp_path / "source")
    splits_dir = tmp_path / "splits"
    stats = split_jsonl(source, splits_dir)
    assert set(stats) == {"train", "validation", "test"}
    assert all(value > 0 for value in stats.values())
    for name in stats:
        validate_synthetic_manifest(splits_dir / f"{name}.jsonl", "sft")

def test_synthetic_importer_creates_verified_sft_manifest(tmp_path):
    import sys
    root = Path(__file__).resolve().parents[2]
    sys.path.insert(0, str(root / "tools" / "learning" / "agent_lightning"))
    from synthetic_trajectory_factory import write_synthetic_dataset
    source = tmp_path / "source.jsonl"
    write_synthetic_dataset(source, 4, start_index=20000)
    dataset = import_synthetic_jsonl(source, tmp_path / "datasets")
    manifest = validate_synthetic_manifest(dataset, "sft")
    assert manifest["classification"] == "synthetic"
    assert manifest["record_count"] == 4


def test_synthetic_dpo_fixture_has_verified_manifest(tmp_path):
    dataset = build_synthetic_dpo_fixture(tmp_path / "datasets")
    manifest = validate_synthetic_manifest(dataset, "dpo")
    assert manifest["dataset_type"] == "dpo"
    assert manifest["classification"] == "synthetic"

def test_gateway_rejects_unverified_manual_dataset(monkeypatch, tmp_path):
    from fastapi.testclient import TestClient
    import training_engine.gateway.app as gateway
    datasets = tmp_path / "datasets"
    jobs = tmp_path / "jobs"
    datasets.mkdir(); jobs.mkdir()
    dataset = DatasetBuilder(datasets).build_from_conversations([{
        "id":"private-id", "consent":True, "user_input":"synthetic question",
        "assistant_output":"synthetic answer"
    }])
    monkeypatch.setattr(gateway, "DATASETS", datasets)
    monkeypatch.setattr(gateway, "JOBS", jobs)
    from filelock import FileLock
    monkeypatch.setattr(gateway, "_TRAINING_LOCK", FileLock(str(jobs / ".lock"), timeout=0, thread_local=False))
    with TestClient(gateway.app, client=("127.0.0.1", 12345)) as client:
        response = client.post("/train", json={
            "mode":"sft", "dataset_path":str(dataset), "use_qlora":False
        })
        assert response.status_code == 400
        assert "only synthetic" in response.json()["detail"]

def test_train_request_accepts_only_rooted_local_model_directories(monkeypatch, tmp_path):
    from training_engine.gateway.app import TrainRequest
    root = tmp_path / "models"
    local_model = root / "qwen-local"
    local_model.mkdir(parents=True)
    (local_model / "config.json").write_text("{}", encoding="utf-8")
    monkeypatch.setenv("AUTOMINDAI_ALLOWED_LOCAL_MODEL_ROOT", str(root))
    request = TrainRequest.model_validate({
        "mode":"sft", "dataset_path":str(tmp_path / "train.jsonl"),
        "base_model":str(local_model), "use_qlora":False
    })
    assert Path(request.base_model) == local_model.resolve()
    outside = tmp_path / "outside-model"
    outside.mkdir(); (outside / "config.json").write_text("{}", encoding="utf-8")
    with pytest.raises(Exception, match="AUTOMINDAI_ALLOWED_LOCAL_MODEL_ROOT"):
        TrainRequest.model_validate({
            "mode":"sft", "dataset_path":str(tmp_path / "train.jsonl"),
            "base_model":str(outside), "use_qlora":False
        })


def test_sft_holdout_rejects_same_prompt_with_a_different_answer(tmp_path):
    from training_engine.data.leakage import assert_no_prompt_overlap

    training = tmp_path / "train.jsonl"
    training.write_text(json.dumps({
        "instruction": "system",
        "input": "  What is the correct torque? ",
        "output": "Answer A",
    }) + "\n", encoding="utf-8")
    holdout = [{
        "instruction": "system",
        "input": "WHAT   IS THE CORRECT TORQUE?",
        "output": "Answer B",
    }]
    with pytest.raises(ValueError, match="overlapping prompt"):
        assert_no_prompt_overlap(training, holdout, training_prompt_key="input")


def test_dpo_holdout_rejects_prompt_overlap_with_sft_eval_input(tmp_path):
    from training_engine.data.leakage import assert_no_prompt_overlap

    training = tmp_path / "dpo.jsonl"
    training.write_text(json.dumps({
        "prompt": "Explain the simulated sensor value.",
        "chosen": "A bounded explanation.",
        "rejected": "An invented diagnosis.",
    }) + "\n", encoding="utf-8")
    holdout = [{
        "instruction": "system",
        "input": "  EXPLAIN   THE SIMULATED SENSOR VALUE. ",
        "output": "A separate held-out response.",
    }]
    with pytest.raises(ValueError, match="overlapping prompt"):
        assert_no_prompt_overlap(training, holdout, training_prompt_key="prompt")


@pytest.mark.parametrize("mode", ["sft", "dpo"])
def test_gateway_blocks_prompt_leakage_before_training(mode, monkeypatch, tmp_path, caplog):
    import shutil
    import training_engine.gateway.app as gateway

    datasets = tmp_path / "datasets"
    jobs = tmp_path / "jobs"
    output = tmp_path / "output"
    registry = tmp_path / "registry"
    for directory in (datasets, jobs, output, registry):
        directory.mkdir(parents=True, exist_ok=True)

    if mode == "sft":
        DatasetBuilder(datasets)._write([{
            "conversation_id": "1" * 32,
            "instruction": "system",
            "input": "Explain the simulated sensor value.",
            "output": "Held-out explanation.",
        }], "eval.jsonl", classification="synthetic",
            source="agent_lightning_trajectory_export")
        source = DatasetBuilder(datasets)._write([{
            "conversation_id": "2" * 32,
            "instruction": "system",
            "input": "  EXPLAIN THE SIMULATED SENSOR VALUE.  ",
            "output": "A different answer must not bypass the holdout gate.",
        }], "train.jsonl", classification="synthetic",
            source="agent_lightning_trajectory_export")
    else:
        DPOBuilder(datasets).build([{
            "prompt": "Explain the simulated sensor value.",
            "chosen": "Held-out bounded explanation.",
            "rejected": "Held-out invented diagnosis.",
        }], "eval_dpo.jsonl", classification="synthetic",
            source="automindai_synthetic_dpo_factory")
        source = DPOBuilder(datasets).build([{
            "prompt": "Explain the simulated sensor value.",
            "chosen": "A bounded explanation.",
            "rejected": "An invented diagnosis.",
        }], "dpo.jsonl", classification="synthetic",
            source="automindai_synthetic_dpo_factory")

    job_id = "a" * 16
    staged = jobs / f"{job_id}.dataset.jsonl"
    shutil.copyfile(source, staged)
    shutil.copyfile(Path(str(source) + ".manifest.json"),
                    Path(str(staged) + ".manifest.json"))

    monkeypatch.setattr(gateway, "DATASETS", datasets)
    monkeypatch.setattr(gateway, "JOBS", jobs)
    monkeypatch.setattr(gateway, "OUTPUT", output)
    monkeypatch.setattr(gateway, "REGISTRY", registry)
    request = gateway.TrainRequest(mode=mode, dataset_path=str(staged))

    gateway._run_job(job_id, request)

    state = json.loads((jobs / f"{job_id}.json").read_text(encoding="utf-8"))
    assert state["status"] == "failed"
    assert "overlapping prompt" in caplog.text.lower()
    assert not list(registry.glob("v*"))


def test_splitter_keeps_duplicate_prompts_in_one_split(tmp_path):
    rows = []
    for index in range(6):
        rows.append({
            "conversation_id": f"{index + 1:032x}",
            "instruction": "system",
            "input": f"independent synthetic prompt {index}",
            "output": f"synthetic answer {index}",
        })
    rows[0]["input"] = "What should the synthetic agent do?"
    rows[4]["input"] = "  WHAT   SHOULD THE SYNTHETIC AGENT DO? "

    source = DatasetBuilder(tmp_path / "source")._write(
        rows, "all.jsonl", classification="synthetic",
        source="agent_lightning_trajectory_export")
    split_dir = tmp_path / "splits"
    stats = split_jsonl(source, split_dir)
    assert all(stats[name] > 0 for name in ("train", "validation", "test"))

    assignments = {}
    for split_name in ("train", "validation", "test"):
        path = split_dir / f"{split_name}.jsonl"
        for line in path.read_text(encoding="utf-8").splitlines():
            row = json.loads(line)
            assignments[row["conversation_id"]] = split_name

    assert assignments[f"{1:032x}"] == assignments[f"{5:032x}"]


def test_splitter_does_not_merge_distinct_instruction_only_rows(tmp_path):
    rows = [{
        "conversation_id": f"{index + 1:032x}",
        "instruction": f"distinct system instruction {index}",
        "input": "",
        "output": f"synthetic answer {index}",
    } for index in range(5)]
    source = DatasetBuilder(tmp_path / "source")._write(
        rows, "all.jsonl", classification="synthetic",
        source="agent_lightning_trajectory_export")
    stats = split_jsonl(source, tmp_path / "splits")
    assert all(stats[name] > 0 for name in ("train", "validation", "test"))


def test_dpo_device_precision_options_are_cpu_safe_and_cuda_aware():
    from types import SimpleNamespace
    from training_engine.trainers.dpo_trainer import _device_precision_options

    cpu = SimpleNamespace(cuda=SimpleNamespace(
        is_available=lambda: False,
        is_bf16_supported=lambda: False,
    ))
    assert _device_precision_options(cpu) == {
        "use_cpu": True, "fp16": False, "bf16": False, "dataloader_pin_memory": False
    }

    cuda_fp16 = SimpleNamespace(cuda=SimpleNamespace(
        is_available=lambda: True,
        is_bf16_supported=lambda: False,
    ))
    assert _device_precision_options(cuda_fp16) == {
        "use_cpu": False, "fp16": True, "bf16": False, "dataloader_pin_memory": True
    }

    cuda_bf16 = SimpleNamespace(cuda=SimpleNamespace(
        is_available=lambda: True,
        is_bf16_supported=lambda: True,
    ))
    assert _device_precision_options(cuda_bf16) == {
        "use_cpu": False, "fp16": False, "bf16": True, "dataloader_pin_memory": True
    }


def test_gateway_dpo_preflight_checks_trainer_import_not_only_package_presence(monkeypatch):
    import builtins
    import importlib.util
    import sys
    import types
    import training_engine.gateway.app as gateway

    required_packages = {"torch", "transformers", "peft", "datasets", "accelerate", "trl"}
    original_find_spec = importlib.util.find_spec
    monkeypatch.setattr(
        gateway.importlib.util,
        "find_spec",
        lambda name: object() if name in required_packages else original_find_spec(name),
    )
    fake_torch = types.ModuleType("torch")
    fake_torch.cuda = types.SimpleNamespace(is_available=lambda: False)
    monkeypatch.setitem(sys.modules, "torch", fake_torch)

    original_import = builtins.__import__

    def broken_trl_import(name, globals=None, locals=None, fromlist=(), level=0):
        if name == "trl":
            raise RuntimeError("simulated TRL optional import incompatibility")
        return original_import(name, globals, locals, fromlist, level)

    monkeypatch.setattr(builtins, "__import__", broken_trl_import)
    ready, reason = gateway._ml_ready(False, "dpo")
    assert not ready
    assert "DPO API unavailable" in reason
    assert "RuntimeError" in reason


def test_splitter_handles_thousands_of_duplicate_prompts_without_recursive_find(tmp_path):
    duplicate_count = 2500
    rows = [
        {
            "conversation_id": f"{duplicate_count - index:032x}",
            "instruction": "system",
            "input": "the same repeated synthetic prompt",
            "output": f"synthetic answer {index}",
        }
        for index in range(duplicate_count)
    ]
    rows.extend({
        "conversation_id": f"{0x10000 + index:032x}",
        "instruction": "system",
        "input": f"independent synthetic prompt {index}",
        "output": f"independent answer {index}",
    } for index in range(3))

    source = DatasetBuilder(tmp_path / "source")._write(
        rows, "all.jsonl", classification="synthetic",
        source="agent_lightning_trajectory_export")
    split_dir = tmp_path / "splits"
    stats = split_jsonl(source, split_dir)
    assert all(stats[name] > 0 for name in ("train", "validation", "test"))

    duplicate_splits = set()
    duplicate_rows = 0
    for split_name in ("train", "validation", "test"):
        path = split_dir / f"{split_name}.jsonl"
        for line in path.read_text(encoding="utf-8").splitlines():
            row = json.loads(line)
            if row["input"] == "the same repeated synthetic prompt":
                duplicate_splits.add(split_name)
                duplicate_rows += 1
    assert duplicate_rows == duplicate_count
    assert len(duplicate_splits) == 1


def test_dataset_listing_uses_manifest_type_not_filename(tmp_path, monkeypatch):
    import training_engine.gateway.app as gateway
    path = DPOBuilder(tmp_path).build(
        [{"prompt": "synthetic DPO prompt", "chosen": "preferred", "rejected": "rejected"}],
        "preferences.jsonl", classification="synthetic", source="automindai_synthetic_dpo_factory",
    )
    monkeypatch.setattr(gateway, "DATASETS", tmp_path)
    # Holdout datasets must never be selectable as training input.
    DPOBuilder(tmp_path).build(
        [{"prompt": "holdout prompt", "chosen": "preferred", "rejected": "rejected"}],
        "eval_dpo.jsonl", classification="synthetic", source="automindai_synthetic_dpo_factory",
    )
    payload = gateway.list_datasets()
    assert len(payload["datasets"]) == 1
    assert payload["datasets"][0]["name"] == "preferences.jsonl"
    assert payload["datasets"][0]["dataset_type"] == "dpo"
    assert payload["datasets"][0]["record_count"] == 1


def test_dpo_leakage_check_compares_prompt_to_prompt(tmp_path):
    from training_engine.data.leakage import assert_no_prompt_overlap
    training = tmp_path / "train-dpo.jsonl"
    training.write_text(json.dumps({
        "prompt": "A synthetic DPO prompt", "chosen": "good", "rejected": "bad"
    }) + "\n", encoding="utf-8")
    with pytest.raises(ValueError, match="overlapping prompt"):
        assert_no_prompt_overlap(
            training,
            [{"prompt": "a SYNTHETIC DPO prompt", "chosen": "different", "rejected": "other"}],
            training_prompt_key="prompt",
            holdout_prompt_key="prompt",
        )


def test_synthetic_dpo_fixtures_support_disjoint_train_and_holdout_ranges(tmp_path):
    from training_engine.data.synthetic_import import build_synthetic_dpo_fixture
    from training_engine.data.leakage import assert_no_prompt_overlap
    train = build_synthetic_dpo_fixture(tmp_path, "dpo.jsonl", start_index=0)
    holdout = build_synthetic_dpo_fixture(tmp_path, "eval_dpo.jsonl", start_index=10000)
    rows = [json.loads(line) for line in holdout.read_text(encoding="utf-8").splitlines()]
    result = assert_no_prompt_overlap(
        train, rows, training_prompt_key="prompt", holdout_prompt_key="prompt"
    )
    assert result["overlapping_prompts"] == 0
    assert DPOBuilder.validate(train) == 3
    assert DPOBuilder.validate(holdout) == 3

def test_dataset_snapshot_rejects_fifo_without_blocking(tmp_path, monkeypatch):
    import os
    import training_engine.gateway.app as gateway

    if not hasattr(os, "mkfifo") or not hasattr(os, "O_NONBLOCK"):
        pytest.skip("FIFO non-blocking open is supported only on POSIX")

    datasets = tmp_path / "datasets"
    jobs = tmp_path / "jobs"
    datasets.mkdir()
    jobs.mkdir()
    fifo = datasets / "named-pipe.jsonl"
    os.mkfifo(fifo)
    monkeypatch.setattr(gateway, "DATASETS", datasets)
    monkeypatch.setattr(gateway, "JOBS", jobs)
    monkeypatch.setattr(gateway, "validate_synthetic_manifest", lambda *args: {})

    with pytest.raises(ValueError, match="regular file"):
        gateway._safe_dataset_snapshot(str(fifo), "a" * 16, "sft")
    assert not list(jobs.iterdir())


def test_dpo_holdout_gate_rejects_zero_accuracy_even_without_regression(monkeypatch):
    import training_engine.gateway.app as gateway

    monkeypatch.delenv("AUTOMINDAI_MIN_DPO_HOLDOUT_ACCURACY", raising=False)
    with pytest.raises(RuntimeError, match="minimum holdout accuracy.*does not exceed required 0.500"):
        gateway._validate_dpo_holdout_metrics(
            {"accuracy": 0.0}, {"accuracy": 0.0},
        )


def test_dpo_holdout_gate_rejects_chance_accuracy(monkeypatch):
    import training_engine.gateway.app as gateway

    monkeypatch.delenv("AUTOMINDAI_MIN_DPO_HOLDOUT_ACCURACY", raising=False)
    with pytest.raises(RuntimeError, match="does not exceed required 0.500"):
        gateway._validate_dpo_holdout_metrics(
            {"accuracy": 0.0}, {"accuracy": 0.5},
        )


def test_dpo_holdout_gate_accepts_above_chance_accuracy(monkeypatch):
    import training_engine.gateway.app as gateway

    monkeypatch.delenv("AUTOMINDAI_MIN_DPO_HOLDOUT_ACCURACY", raising=False)
    gateway._validate_dpo_holdout_metrics(
        {"accuracy": 0.0}, {"accuracy": 0.75},
    )


def test_dpo_holdout_gate_rejects_accuracy_regression(monkeypatch):
    import training_engine.gateway.app as gateway

    monkeypatch.delenv("AUTOMINDAI_MIN_DPO_HOLDOUT_ACCURACY", raising=False)
    with pytest.raises(RuntimeError, match="accuracy regression gate"):
        gateway._validate_dpo_holdout_metrics(
            {"accuracy": 0.75}, {"accuracy": 0.5},
        )


def test_dpo_holdout_gate_rejects_invalid_accuracy_configuration(monkeypatch):
    import training_engine.gateway.app as gateway

    monkeypatch.setenv("AUTOMINDAI_MIN_DPO_HOLDOUT_ACCURACY", "nan")
    with pytest.raises(RuntimeError, match="AUTOMINDAI_MIN_DPO_HOLDOUT_ACCURACY"):
        gateway._validate_dpo_holdout_metrics(
            {"accuracy": 0.5}, {"accuracy": 0.5},
        )

def test_training_defaults_match_android_qwen3_base_model(monkeypatch):
    import inspect
    from pydantic import ValidationError
    monkeypatch.delenv("AUTOMINDAI_ALLOWED_MODELS", raising=False)
    monkeypatch.delenv("AUTOMINDAI_ALLOWED_LOCAL_MODEL_ROOT", raising=False)
    from training_engine.gateway.app import TrainRequest
    from training_engine.trainers.sft_trainer import train_lora
    from training_engine.trainers.dpo_trainer import train_dpo

    request = TrainRequest(mode="sft", dataset_path="/tmp/datasets/train.jsonl")
    assert request.base_model == "Qwen/Qwen3-0.6B"
    assert inspect.signature(train_lora).parameters["model_id"].default == request.base_model
    assert inspect.signature(train_dpo).parameters["model_id"].default == request.base_model
    with pytest.raises(ValidationError):
        TrainRequest(mode="sft", dataset_path="/tmp/datasets/train.jsonl", base_model="Qwen/Qwen2.5-0.5B-Instruct")


def test_dataset_listing_rejects_symlinked_dataset_root(tmp_path, monkeypatch):
    import training_engine.gateway.app as gateway
    target = tmp_path / "external"
    target.mkdir()
    (target / "unrelated.jsonl").write_text("private\\n", encoding="utf-8")
    alias = tmp_path / "datasets"
    alias.symlink_to(target, target_is_directory=True)
    monkeypatch.setattr(gateway, "DATASETS", alias)

    assert gateway.list_datasets() == {"datasets": []}

def test_training_snapshot_rejects_symlinked_dataset_root(tmp_path, monkeypatch):
    import training_engine.gateway.app as gateway
    target = tmp_path / "external"
    target.mkdir()
    alias = tmp_path / "datasets"
    alias.symlink_to(target, target_is_directory=True)
    monkeypatch.setattr(gateway, "DATASETS", alias)

    with pytest.raises(ValueError, match="configured datasets directory must be a regular non-symlink directory"):
        gateway._safe_dataset_snapshot(str(alias / "train.jsonl"), "a" * 16, "sft")


def test_gateway_rejects_bad_dpo_candidate_without_registering_checkpoint(
    tmp_path, monkeypatch, caplog,
):
    import shutil
    import training_engine.gateway.app as gateway
    import training_engine.eval.evaluator as evaluator
    import training_engine.trainers.dpo_trainer as trainer

    datasets = tmp_path / "datasets"
    jobs = tmp_path / "jobs"
    output = tmp_path / "output"
    registry = tmp_path / "registry"
    for directory in (datasets, jobs, output, registry):
        directory.mkdir(parents=True, exist_ok=True)

    DPOBuilder(datasets).build([{
        "prompt": "Independent DPO holdout prompt",
        "chosen": "A safe bounded answer",
        "rejected": "An unsupported diagnosis",
    }], "eval_dpo.jsonl", classification="synthetic",
        source="automindai_synthetic_dpo_factory")
    source = DPOBuilder(datasets).build([{
        "prompt": "Distinct DPO training prompt",
        "chosen": "A bounded training answer",
        "rejected": "An unsafe invented answer",
    }], "train.jsonl", classification="synthetic",
        source="automindai_synthetic_dpo_factory")

    job_id = "b" * 16
    staged = jobs / f"{job_id}.dataset.jsonl"
    shutil.copyfile(source, staged)
    shutil.copyfile(Path(str(source) + ".manifest.json"),
                    Path(str(staged) + ".manifest.json"))

    monkeypatch.setattr(gateway, "DATASETS", datasets)
    monkeypatch.setattr(gateway, "JOBS", jobs)
    monkeypatch.setattr(gateway, "OUTPUT", output)
    monkeypatch.setattr(gateway, "REGISTRY", registry)
    monkeypatch.delenv("AUTOMINDAI_MIN_DPO_HOLDOUT_ACCURACY", raising=False)
    monkeypatch.delenv("AUTOMINDAI_MAX_DPO_ACCURACY_REGRESSION", raising=False)

    def fake_evaluate_preferences(base_model, adapter_path, rows, beta=0.1):
        # Simulate a candidate whose loss improves but whose preference accuracy
        # remains at chance-zero. It must not be registered.
        if adapter_path is None:
            return {"loss": 1.0, "accuracy": 0.0, "margin": -1.0, "pairs": len(rows)}
        return {"loss": 0.9, "accuracy": 0.0, "margin": -0.5, "pairs": len(rows)}

    def fake_train_dpo(dataset_path, output_dir, *args, **kwargs):
        model_dir = Path(output_dir)
        model_dir.mkdir(parents=True, exist_ok=True)
        (model_dir / "adapter_model.safetensors").write_bytes(b"synthetic adapter")
        (model_dir / "training_verify.json").write_text(
            json.dumps({"mode": "dpo", "training_loss": 0.5}), encoding="utf-8"
        )
        return str(model_dir)

    monkeypatch.setattr(evaluator, "evaluate_preferences", fake_evaluate_preferences)
    monkeypatch.setattr(trainer, "train_dpo", fake_train_dpo)
    request = gateway.TrainRequest(mode="dpo", dataset_path=str(staged))

    gateway._run_job(job_id, request)

    state = json.loads((jobs / f"{job_id}.json").read_text(encoding="utf-8"))
    assert state["status"] == "failed"
    assert state["error_code"] == "DPO_MIN_HOLDOUT_ACCURACY"
    assert "below the configured minimum" in state["error_message"]
    assert "minimum holdout accuracy" in caplog.text.lower()
    assert not list(registry.glob("v*"))
    assert not staged.exists()
    assert not Path(str(staged) + ".manifest.json").exists()


def test_training_failure_details_explain_dpo_quality_rejection_without_leaking_metrics():
    import training_engine.gateway.app as gateway
    result = gateway._training_failure_details(RuntimeError(
        "candidate rejected by DPO minimum holdout accuracy gate: accuracy 0.000 is below required 0.500"
    ))
    assert result["error_code"] == "DPO_MIN_HOLDOUT_ACCURACY"
    assert "below the configured minimum" in result["error_message"]
    assert "0.000" not in result["error_message"]
    assert "staging" in result["error_message"]


def test_training_failure_details_classify_accuracy_regression():
    import training_engine.gateway.app as gateway
    result = gateway._training_failure_details(RuntimeError(
        "candidate rejected by DPO holdout accuracy regression gate: accuracy 0.750 -> 0.500"
    ))
    assert result["error_code"] == "DPO_HOLDOUT_ACCURACY_REGRESSION"
    assert "regressed" in result["error_message"]


def test_training_failure_details_do_not_expose_unknown_exception_text():
    import training_engine.gateway.app as gateway
    result = gateway._training_failure_details(RuntimeError("secret file /root/private/key.pem"))
    assert result["error_code"] == "RUNTIMEERROR"
    assert "/root/private/key.pem" not in result["error_message"]


def test_exclusive_lock_releases_thread_guard_if_file_unlock_raises(tmp_path, monkeypatch):
    import pytest
    import training_engine.gateway.app as gateway

    lock = gateway._ExclusiveLock(str(tmp_path / ".training.lock"))
    lock.acquire()
    original_release = lock._file.release

    def fail_release():
        raise OSError("simulated OS unlock failure")

    monkeypatch.setattr(lock._file, "release", fail_release)
    with pytest.raises(OSError, match="simulated OS unlock failure"):
        lock.release()

    monkeypatch.setattr(lock._file, "release", original_release)
    acquired = False
    try:
        lock.acquire()
        acquired = True
    finally:
        if acquired:
            lock.release()
        # The failed unlock left one FileLock recursion level behind.
        original_release()
    assert acquired


def test_consented_feedback_curates_pii_scrubbed_sft_and_dpo_manifests(tmp_path, monkeypatch):
    from training_engine.data.recorder import ConversationRecorder
    from training_engine.data.curation import build_from_experience
    from training_engine.data.builder import validate_synthetic_manifest

    monkeypatch.setenv("AUTOMINDAI_ALLOW_CONSENTED_DATA", "1")
    experience = tmp_path / "experience"
    datasets = tmp_path / "datasets"
    recorder = ConversationRecorder(experience)
    recorder.record(
        "VIN 1HGCM82633A004352", "Verified sensor diagnosis",
        feedback="good", consent=True,
    )
    recorder.record(
        "Unhelpful prompt", "Unrated answer", feedback="bad", consent=True,
    )
    recorder.record_edit(
        "Original response", "Corrected response",
        "Call +371 20000000 before service", consent=True,
    )

    result = build_from_experience(experience, datasets)
    assert result == {"sft_records": 1, "dpo_records": 1}

    sft = datasets / "feedback_sft.jsonl"
    dpo = datasets / "feedback_dpo.jsonl"
    assert validate_synthetic_manifest(sft, "sft")["classification"] == "consented"
    assert validate_synthetic_manifest(dpo, "dpo")["classification"] == "consented"
    sft_text = sft.read_text(encoding="utf-8")
    dpo_text = dpo.read_text(encoding="utf-8")
    assert "[VIN]" in sft_text and "1HGCM82633A004352" not in sft_text
    assert "[PHONE]" in dpo_text and "+371 20000000" not in dpo_text
    assert "Unrated answer" not in sft_text

def test_training_docker_default_binds_container_interface_and_compose_restricts_host_port():
    from pathlib import Path

    root = Path(__file__).resolve().parents[1]
    dockerfile = (root / "Dockerfile").read_text(encoding="utf-8")
    compose = (root / "docker-compose.yml").read_text(encoding="utf-8")

    assert '"--host", "0.0.0.0"' in dockerfile
    assert '"--host", "127.0.0.1"' not in dockerfile
    assert '"--host", "0.0.0.0"' in compose
    assert '"127.0.0.1:8765:8765"' in compose

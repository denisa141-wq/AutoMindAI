from __future__ import annotations

import hashlib
import json
import os
from pathlib import Path

import pytest

from training_engine import approval
from training_engine.registry.checkpoint_manager import CheckpointManager, _open_regular_file


def _manager_with_candidate(tmp_path: Path):
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    password = b"checkpoint-test-password"
    approval.generate_keys(private_key, public_key, password)

    source = tmp_path / "adapter"
    source.mkdir()
    (source / "adapter.bin").write_bytes(b"candidate adapter bytes")
    root = tmp_path / "registry"
    manager = CheckpointManager(root, public_key)
    version = manager.register(source, {"holdout_loss": 0.25}, "base-model")
    return manager, root, private_key, password, version


def test_version_info_returns_only_a_manifest_verified_candidate(tmp_path: Path):
    manager, root, private_key, password, version = _manager_with_candidate(tmp_path)
    details = manager.version_info(version)
    assert details["version"] == version
    assert details["base_model"] == "base-model"
    assert (Path(details["path"]) / "manifest.sha256.json").is_file()

    payload = Path(details["path"]) / "adapter.bin"
    payload.write_bytes(b"tampered")
    with pytest.raises(RuntimeError, match="integrity"):
        manager.version_info(version)


def test_active_pointer_is_verified_against_owner_signature_and_manifest(tmp_path: Path):
    manager, root, private_key, password, version = _manager_with_candidate(tmp_path)
    signature = approval.sign(private_key, password, manager.approval_request(version))
    active_path = manager.activate(version, signature)
    assert manager.active_path() == active_path

    source = tmp_path / "second-adapter"
    source.mkdir()
    (source / "adapter.bin").write_bytes(b"different candidate bytes")
    second_version = manager.register(source, {"holdout_loss": 0.2}, "base-model")
    second_path = root / second_version
    second_manifest = second_path / "manifest.sha256.json"
    second_digest = hashlib.sha256(second_manifest.read_bytes()).hexdigest()

    active_file = root / "active.json"
    active = json.loads(active_file.read_text(encoding="utf-8"))
    active["version"] = second_version
    active["path"] = str(second_path)
    active["manifest_sha256"] = second_digest
    # Keep the first candidate's signature: swapping the target must not activate it.
    active_file.write_text(json.dumps(active), encoding="utf-8")

    with pytest.raises(PermissionError, match="signature"):
        manager.active_path()


def test_active_pointer_tampering_and_missing_public_key_fail_closed(tmp_path: Path):
    manager, root, private_key, password, version = _manager_with_candidate(tmp_path)
    signature = approval.sign(private_key, password, manager.approval_request(version))
    manager.activate(version, signature)

    active_file = root / "active.json"
    active = json.loads(active_file.read_text(encoding="utf-8"))
    active["signature"] = "not-a-valid-signature"
    active_file.write_text(json.dumps(active), encoding="utf-8")
    with pytest.raises(PermissionError, match="signature"):
        manager.active_path()

    # Even a valid-looking pointer cannot be trusted without the configured owner key.
    active["signature"] = signature
    active_file.write_text(json.dumps(active), encoding="utf-8")
    untrusted_manager = CheckpointManager(root)
    with pytest.raises(PermissionError, match="public key"):
        untrusted_manager.active_path()


def test_manifest_tampering_after_activation_invalidates_active_pointer(tmp_path: Path):
    manager, root, private_key, password, version = _manager_with_candidate(tmp_path)
    signature = approval.sign(private_key, password, manager.approval_request(version))
    manager.activate(version, signature)

    manifest_path = root / version / "manifest.sha256.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    manifest["adapter.bin"] = "0" * 64
    manifest_path.write_text(json.dumps(manifest), encoding="utf-8")

    with pytest.raises(RuntimeError, match="integrity"):
        manager.active_path()


def test_active_pointer_symlink_is_rejected(tmp_path: Path):
    manager, root, private_key, password, version = _manager_with_candidate(tmp_path)
    signature = approval.sign(private_key, password, manager.approval_request(version))
    manager.activate(version, signature)

    pointer = root / "active.json"
    outside = tmp_path / "outside-active.json"
    outside.write_bytes(pointer.read_bytes())
    pointer.unlink()
    pointer.symlink_to(outside)

    with pytest.raises(RuntimeError, match="symlink"):
        manager.active_path()


def test_active_pointer_non_regular_file_is_rejected_without_blocking(tmp_path: Path):
    if not hasattr(os, "mkfifo"):
        pytest.skip("FIFO creation is unavailable on this platform")

    manager, root, _, _, _ = _manager_with_candidate(tmp_path)
    pointer = root / "active.json"
    os.mkfifo(pointer)

    with pytest.raises(RuntimeError, match="regular file"):
        manager.active_path()


def test_active_pointer_oversized_file_is_rejected(tmp_path: Path):
    manager, root, _, _, _ = _manager_with_candidate(tmp_path)
    pointer = root / "active.json"
    pointer.write_bytes(b" " * (64 * 1024 + 1))

    with pytest.raises(RuntimeError, match="too large"):
        manager.active_path()


def test_registry_index_symlink_is_rejected_after_manager_initialization(tmp_path: Path):
    manager, root, _, _, _ = _manager_with_candidate(tmp_path)
    outside = tmp_path / "outside-index.json"
    outside.write_text("[]", encoding="utf-8")
    manager.index.unlink()
    manager.index.symlink_to(outside)

    with pytest.raises(RuntimeError, match="symlink"):
        manager.list_versions()


def test_oversized_manifest_fails_integrity_validation(tmp_path: Path):
    manager, root, private_key, password, version = _manager_with_candidate(tmp_path)
    signature = approval.sign(private_key, password, manager.approval_request(version))
    manager.activate(version, signature)

    manifest_path = root / version / "manifest.sha256.json"
    manifest_path.write_text(" " * (1024 * 1024 + 1), encoding="utf-8")
    with pytest.raises(RuntimeError, match="integrity"):
        manager.active_path()


def test_legacy_unsigned_active_pointer_is_rejected(tmp_path: Path):
    manager, root, _, _, version = _manager_with_candidate(tmp_path)
    path = root / version
    (root / "active.json").write_text(
        json.dumps({"version": version, "path": str(path)}),
        encoding="utf-8",
    )
    with pytest.raises(RuntimeError, match="schema"):
        manager.active_path()


def test_rollback_requires_rollback_specific_owner_signature(tmp_path: Path):
    manager, _, private_key, password, version = _manager_with_candidate(tmp_path)
    activation_signature = approval.sign(
        private_key, password, manager.approval_request(version, "activate")
    )
    with pytest.raises(PermissionError, match="rollback"):
        manager.rollback(version, activation_signature)

    rollback_signature = approval.sign(
        private_key, password, manager.approval_request(version, "rollback")
    )
    active_path = manager.rollback(version, rollback_signature)
    assert manager.active_path() == active_path




@pytest.mark.parametrize("target,mode", [("directory", 0o777), ("file", 0o666)])
def test_candidate_rejects_paths_writable_by_other_users(tmp_path: Path, target: str, mode: int):
    if not hasattr(os, "geteuid"):
        pytest.skip("POSIX ownership checks are unavailable")

    source = tmp_path / "adapter"
    source.mkdir()
    payload = source / "adapter.bin"
    payload.write_bytes(b"candidate adapter bytes")
    (source if target == "directory" else payload).chmod(mode)

    manager = CheckpointManager(tmp_path / "registry")
    with pytest.raises(ValueError, match="writable by another user"):
        manager.register(source, {"holdout_loss": 0.25}, "base-model")



def test_secure_file_open_rejects_symlinked_ancestor_directory(tmp_path: Path):
    if (
        os.open not in os.supports_dir_fd
        or not hasattr(os, "O_DIRECTORY")
        or not hasattr(os, "O_NOFOLLOW")
    ):
        pytest.skip("descriptor-relative no-follow opens are unavailable")

    real_parent = tmp_path / "real-parent"
    nested = real_parent / "nested"
    nested.mkdir(parents=True)
    target = nested / "index.json"
    target.write_text("[]", encoding="utf-8")
    linked_parent = tmp_path / "linked-parent"
    linked_parent.symlink_to(real_parent, target_is_directory=True)

    with pytest.raises(RuntimeError, match="symlink|unsafe path"):
        _open_regular_file(linked_parent / "nested" / "index.json", "registry index")

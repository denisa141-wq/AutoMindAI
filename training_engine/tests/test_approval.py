import os
from pathlib import Path

import pytest

from cryptography.exceptions import UnsupportedAlgorithm

from training_engine import approval


def test_ed25519_owner_approval_round_trip(tmp_path: Path):
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    message = b'{"action":"activate","version":"v20261224_000000_deadbeef"}'

    approval.generate_keys(private_key, public_key, b"test-only-password")
    signature = approval.sign(private_key, b"test-only-password", message)

    assert approval.verify_signature(public_key, message, signature)
    assert not approval.verify_signature(public_key, message + b"changed", signature)


def test_key_generation_refuses_overwrite_and_same_path(tmp_path: Path):
    private_key = tmp_path / "owner.pem"
    public_key = tmp_path / "owner-public.pem"
    approval.generate_keys(private_key, public_key, b"test-only-password")

    try:
        approval.generate_keys(private_key, public_key, b"another-password")
    except FileExistsError:
        pass
    else:
        raise AssertionError("existing key files must never be overwritten")

    same_path = tmp_path / "same.pem"
    try:
        approval.generate_keys(same_path, same_path, b"test-only-password")
    except ValueError:
        pass
    else:
        raise AssertionError("private and public key paths must differ")


def test_signature_verification_fails_closed_for_unsupported_key(monkeypatch, tmp_path: Path):
    public_key = tmp_path / "unsupported.pem"
    public_key.write_bytes(b"synthetic unsupported key")

    def reject_key(_):
        raise UnsupportedAlgorithm("unsupported public key algorithm")

    monkeypatch.setattr(approval.serialization, "load_pem_public_key", reject_key)
    assert not approval.verify_signature(public_key, b"message", "c2lnbmF0dXJl")



def test_source_change_approval_is_bound_to_exact_diff_and_operation(tmp_path: Path):
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    approval.generate_keys(private_key, public_key, b"test-only-password")

    args = {
        "repository": "denisa141-wq/AutoMindAI",
        "base_sha": "a" * 40,
        "head_sha": "b" * 40,
        "diff_sha256": "c" * 64,
        "files": ["src/learning/apsds_planner.cpp", "tests/apsds_planner_tests.cpp"],
        "action": "apply",
    }
    message = approval.source_change_approval_message(**args)
    signature = approval.sign(private_key, b"test-only-password", message)

    assert approval.verify_source_change_approval(
        public_key, **args, signature=signature
    )
    assert not approval.verify_source_change_approval(
        public_key, **{**args, "diff_sha256": "d" * 64}, signature=signature
    )
    assert not approval.verify_source_change_approval(
        public_key, **{**args, "head_sha": "e" * 40}, signature=signature
    )
    assert not approval.verify_source_change_approval(
        public_key, **{**args, "action": "merge"}, signature=signature
    )


def test_source_change_approval_rejects_noncanonical_paths_and_invalid_shas():
    import pytest

    with pytest.raises(ValueError, match="unsafe"):
        approval.source_change_approval_message(
            "denisa141-wq/AutoMindAI", "a" * 40, "b" * 40,
            "c" * 64, ["src/../main.cpp"]
        )
    with pytest.raises(ValueError, match="duplicates"):
        approval.source_change_approval_message(
            "denisa141-wq/AutoMindAI", "a" * 40, "b" * 40,
            "c" * 64, ["src/main.cpp", "src/main.cpp"]
        )
    with pytest.raises(ValueError, match="full Git commit SHA"):
        approval.source_change_approval_message(
            "denisa141-wq/AutoMindAI", "a", "b" * 40,
            "c" * 64, ["src/main.cpp"]
        )


def test_source_change_approval_normalizes_file_order_and_rejects_bad_action():
    args = {
        "repository": "denisa141-wq/AutoMindAI",
        "base_sha": "a" * 40,
        "head_sha": "b" * 40,
        "diff_sha256": "c" * 64,
        "action": "apply",
    }
    left = approval.source_change_approval_message(
        **args, files=["src/a.cpp", "src/b.cpp"]
    )
    right = approval.source_change_approval_message(
        **args, files=["src/b.cpp", "src/a.cpp"]
    )
    assert left == right

    import pytest
    with pytest.raises(ValueError, match="action"):
        approval.source_change_approval_message(
            **{**args, "action": []}, files=["src/a.cpp"]
        )


def test_key_verification_rejects_symlink_special_and_oversized_files(tmp_path: Path):
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    approval.generate_keys(private_key, public_key, b"test-only-password")

    linked_key = tmp_path / "linked-public.pem"
    try:
        linked_key.symlink_to(public_key)
    except (OSError, NotImplementedError):
        pass  # Some Windows runners do not grant symlink creation privileges.
    else:
        assert not approval.verify_signature(linked_key, b"message", "c2lnbmF0dXJl")

    oversized = tmp_path / "oversized-public.pem"
    oversized.write_bytes(b"x" * (64 * 1024 + 1))
    assert not approval.verify_signature(oversized, b"message", "c2lnbmF0dXJl")

    if hasattr(os, "mkfifo"):
        fifo = tmp_path / "public-key.fifo"
        os.mkfifo(fifo)
        # Verification must reject a FIFO without blocking on its open/read.
        assert not approval.verify_signature(fifo, b"message", "c2lnbmF0dXJl")
        with pytest.raises(ValueError, match="regular"):
            approval.sign(fifo, b"test-only-password", b"message")


def test_private_key_signing_rejects_symlink_and_oversized_files(tmp_path: Path):
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    approval.generate_keys(private_key, public_key, b"test-only-password")

    linked_key = tmp_path / "linked-private.pem"
    try:
        linked_key.symlink_to(private_key)
    except (OSError, NotImplementedError):
        pass  # The oversized-file assertion still runs when symlinks are unavailable.
    else:
        with pytest.raises(ValueError, match="regular non-symlink"):
            approval.sign(linked_key, b"test-only-password", b"message")

    oversized = tmp_path / "oversized-private.pem"
    oversized.write_bytes(b"x" * (64 * 1024 + 1))
    with pytest.raises(ValueError, match="size limit"):
        approval.sign(oversized, b"test-only-password", b"message")


def test_private_key_signing_requires_owner_only_permissions_on_posix(tmp_path: Path):
    if os.name != "posix":
        pytest.skip("POSIX private-key mode checks are unavailable")
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    approval.generate_keys(private_key, public_key, b"test-only-password")
    private_key.chmod(0o644)
    with pytest.raises(ValueError, match="permissions"):
        approval.sign(private_key, b"test-only-password", b"message")


def test_key_open_rejects_regular_file_replacement_race(monkeypatch, tmp_path: Path):
    if os.name != "posix":
        pytest.skip("inode identity checks require POSIX file metadata")
    private_key = tmp_path / "owner-private.pem"
    public_key = tmp_path / "owner-public.pem"
    approval.generate_keys(private_key, public_key, b"test-only-password")

    original_open = os.open
    replaced = False

    def replace_before_open(path, flags, *args, **kwargs):
        nonlocal replaced
        if Path(path) == private_key and not replaced:
            replaced = True
            backup = tmp_path / "original-private.pem"
            os.replace(private_key, backup)
            private_key.write_bytes(backup.read_bytes())
            private_key.chmod(0o600)
        return original_open(path, flags, *args, **kwargs)

    monkeypatch.setattr(approval.os, "open", replace_before_open)
    with pytest.raises(ValueError, match="changed during secure open"):
        approval.sign(private_key, b"test-only-password", b"message")

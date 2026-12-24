from pathlib import Path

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

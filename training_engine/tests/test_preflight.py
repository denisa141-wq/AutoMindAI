import training_engine.preflight as preflight


def test_preflight_checks_declared_gateway_dependencies_only(monkeypatch):
    ml_packages = {
        "torch", "transformers", "peft", "trl", "accelerate",
        "datasets", "bitsandbytes", "safetensors",
    }
    checked = []

    def fake_find_spec(name):
        checked.append(name)
        return None if name in ml_packages else object()

    monkeypatch.setattr(preflight.importlib.util, "find_spec", fake_find_spec)
    report = preflight.collect_report()

    assert "yaml" not in checked
    assert set(report["core_packages"]) == {
        "fastapi", "uvicorn", "pydantic", "filelock", "httpx"
    }
    assert not any(item.startswith("missing core packages:") for item in report["blockers"])
    assert not report["ready_for_cpu_training"]
    assert any(item.startswith("missing CPU training packages:") for item in report["blockers"])


def test_preflight_does_not_confuse_installed_trl_with_usable_dpo_api(monkeypatch):
    import sys
    from types import SimpleNamespace
    import training_engine.preflight as preflight

    # Make the preflight result deterministic on gateway-only CI runners that
    # intentionally do not install the optional ML runtime packages.
    ml_packages = {
        "torch", "transformers", "peft", "trl", "accelerate",
        "datasets", "bitsandbytes", "safetensors",
    }
    original_find_spec = preflight.importlib.util.find_spec
    monkeypatch.setattr(
        preflight.importlib.util,
        "find_spec",
        lambda name: object() if name in ml_packages else original_find_spec(name),
    )
    monkeypatch.setitem(
        sys.modules,
        "torch",
        SimpleNamespace(
            __version__="test",
            version=SimpleNamespace(cuda=None),
            cuda=SimpleNamespace(is_available=lambda: False),
        ),
    )
    monkeypatch.setattr(preflight, "_check_dpo_api",
                        lambda: (False, "RuntimeError: incompatible optional dependency"))
    report = preflight.collect_report()
    assert report["ready_for_cpu_training"]
    assert report["ml_packages"]["trl"]
    assert not report["dpo_api_available"]
    assert not report["ready_for_dpo_cpu"]
    assert any("TRL DPO API import failed" in item for item in report["blockers"])

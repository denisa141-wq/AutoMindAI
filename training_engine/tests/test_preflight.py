import training_engine.preflight as preflight


def test_preflight_checks_declared_gateway_dependencies_only(monkeypatch):
    checked = []
    ml_packages = {
        "torch", "transformers", "peft", "trl", "accelerate",
        "datasets", "bitsandbytes", "safetensors",
    }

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

import importlib
import sys
import types

import numpy as np
import pytest


class FakeModel:
    def __init__(self, name, device, local_files_only):
        self.name = name
        self.local_files_only = local_files_only

    def get_sentence_embedding_dimension(self):
        return 384

    def encode(self, text, **kwargs):
        assert kwargs["normalize_embeddings"] is True
        return np.ones(384, dtype=np.float32)


def test_embedding_engine_uses_one_model_and_normalized_vector(monkeypatch):
    fake_module = types.ModuleType("sentence_transformers")
    fake_module.SentenceTransformer = FakeModel
    monkeypatch.setitem(sys.modules, "sentence_transformers", fake_module)
    sys.modules.pop("app.embeddings", None)
    module = importlib.import_module("app.embeddings")
    engine = module.EmbeddingEngine("fake-model", 384, local_files_only=True)

    vector = engine.encode("  проверка памяти  ")

    assert len(vector) == 384
    assert all(value == 1.0 for value in vector)
    assert engine._model.local_files_only is True


def test_embedding_engine_rejects_empty_text(monkeypatch):
    fake_module = types.ModuleType("sentence_transformers")
    fake_module.SentenceTransformer = FakeModel
    monkeypatch.setitem(sys.modules, "sentence_transformers", fake_module)
    sys.modules.pop("app.embeddings", None)
    module = importlib.import_module("app.embeddings")

    with pytest.raises(ValueError):
        module.EmbeddingEngine("fake-model", 384).encode("   ")


def test_embedding_engine_does_not_publish_wrong_dimension_model(monkeypatch):
    class WrongDimensionModel(FakeModel):
        def get_sentence_embedding_dimension(self):
            return 128

    fake_module = types.ModuleType("sentence_transformers")
    fake_module.SentenceTransformer = WrongDimensionModel
    monkeypatch.setitem(sys.modules, "sentence_transformers", fake_module)
    sys.modules.pop("app.embeddings", None)
    module = importlib.import_module("app.embeddings")
    engine = module.EmbeddingEngine("fake-model", 384, local_files_only=True)

    with pytest.raises(RuntimeError, match="dimension"):
        engine.encode("тест")
    assert engine._model is None


def test_embedding_inference_is_serialized(monkeypatch):
    import threading
    import time

    state = {"active": 0, "maximum": 0}
    guard = threading.Lock()

    class ConcurrentModel(FakeModel):
        def encode(self, text, **kwargs):
            with guard:
                state["active"] += 1
                state["maximum"] = max(state["maximum"], state["active"])
            time.sleep(0.03)
            with guard:
                state["active"] -= 1
            return np.ones(384, dtype=np.float32)

    fake_module = types.ModuleType("sentence_transformers")
    fake_module.SentenceTransformer = ConcurrentModel
    monkeypatch.setitem(sys.modules, "sentence_transformers", fake_module)
    sys.modules.pop("app.embeddings", None)
    module = importlib.import_module("app.embeddings")
    engine = module.EmbeddingEngine("fake-model", 384, local_files_only=True)

    threads = [threading.Thread(target=engine.encode, args=(f"note {i}",)) for i in range(6)]
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()

    assert state["maximum"] == 1

import json
import urllib.error
from io import BytesIO

import pytest

from qdrant_memory_index import QdrantError, QdrantMemoryIndex


class Response:
    def __init__(self, body=b'{"result":{}}', status=200):
        self.status = status
        self.body = body
    def read(self, size=-1):
        return self.body[:size]
    def __enter__(self): return self
    def __exit__(self, *args): return False


class Opener:
    def __init__(self, responses): self.responses = list(responses); self.requests = []
    def open(self, request, timeout):
        self.requests.append((request, timeout))
        response = self.responses.pop(0)
        if isinstance(response, Exception): raise response
        return response


def make_index():
    return QdrantMemoryIndex("http://127.0.0.1:6333", "automindai-memory", 3,
                             lambda text: [0.1, 0.2, 0.3], api_key="local-test-key", provider_id="embed-v1")


def test_endpoint_rejects_plain_http_remote_and_credentials_in_url():
    with pytest.raises(ValueError): QdrantMemoryIndex("http://qdrant.example:6333", "m", 3, lambda _: [1, 0, 0])
    with pytest.raises(ValueError): QdrantMemoryIndex("https://user:pass@qdrant.example", "m", 3, lambda _: [1, 0, 0])


def test_collection_created_when_missing(monkeypatch):
    index = make_index(); opener = Opener([Response(b'', 404), Response(b'{"result":true}', 200)])
    monkeypatch.setattr(index, "_opener", opener)
    index.ensure_collection()
    assert [r.get_method() for r, _ in opener.requests] == ["GET", "PUT"]
    assert json.loads(opener.requests[1][0].data) == {"vectors": {"size": 3, "distance": "Cosine"}}


def test_existing_collection_dimension_mismatch_rejected(monkeypatch):
    index = make_index()
    body = {"result": {"config": {"params": {"vectors": {"size": 4, "distance": "Cosine"}}}}}
    monkeypatch.setattr(index, "_opener", Opener([Response(json.dumps(body).encode())]))
    with pytest.raises(QdrantError): index.ensure_collection()


def test_upsert_payload_minimizes_metadata_and_sends_api_key(monkeypatch):
    index = make_index(); opener = Opener([Response(b'{"result":{"status":"completed"}}')])
    monkeypatch.setattr(index, "_opener", opener)
    index.upsert_embedding("mem-1", "private memory text", {"category": "repair", "importance": .8, "secret": "do-not-send"})
    request = opener.requests[0][0]
    body = json.loads(request.data)
    assert body["points"][0]["payload"] == {"memory_id": "mem-1", "embedding_provider_id": "embed-v1", "category": "repair", "importance": .8}
    import uuid
    assert body["points"][0]["id"] == str(uuid.uuid5(uuid.NAMESPACE_URL, "automindai-memory:mem-1"))
    assert b"private memory text" not in request.data and b"do-not-send" not in request.data
    assert request.get_header("Api-key") == "local-test-key"


def test_search_returns_only_canonical_memory_ids(monkeypatch):
    index = make_index(); body = {"result": [
        {"payload": {"memory_id": "mem-2", "content": "must-not-be-read"}},
        {"payload": {"memory_id": "mem-1"}}, {"payload": {"memory_id": 7}}
    ]}
    opener = Opener([Response(json.dumps(body).encode())]); monkeypatch.setattr(index, "_opener", opener)
    assert index.search_embedding([.1, .2, .3], 10) == ["mem-2", "mem-1"]
    query = json.loads(opener.requests[0][0].data)
    assert query["with_payload"] == ["memory_id"]
    assert query["filter"]["must"][0]["match"]["value"] == "embed-v1"


def test_delete_uses_wait_and_id(monkeypatch):
    index = make_index(); opener = Opener([Response(b'{"result":true}')]); monkeypatch.setattr(index, "_opener", opener)
    index.delete_embedding("mem-9")
    assert opener.requests[0][0].full_url.endswith("/points/delete?wait=true")
    import uuid
    assert json.loads(opener.requests[0][0].data) == {"points": [str(uuid.uuid5(uuid.NAMESPACE_URL, "automindai-memory:mem-9"))]}


def test_invalid_embedding_and_limits_are_rejected(monkeypatch):
    index = make_index(); opener = Opener([]); monkeypatch.setattr(index, "_opener", opener)
    invalid = QdrantMemoryIndex("http://127.0.0.1", "m", 3, lambda _: [float('nan'), 0, 1], provider_id="embed-v1")
    with pytest.raises(ValueError): invalid.upsert_embedding("mem", "text", {})
    with pytest.raises(ValueError): index.search_embedding([1, 0, 0], True)
    assert not opener.requests


def test_duplicate_json_keys_are_rejected(monkeypatch):
    index = make_index(); opener = Opener([Response(b'{"result":[],"result":[]}')]); monkeypatch.setattr(index, "_opener", opener)
    with pytest.raises(QdrantError): index.search_embedding([1, 0, 0])


def test_redirect_is_not_followed(monkeypatch):
    index = make_index()
    opener = Opener([urllib.error.HTTPError("http://127.0.0.1", 302, "redirect", {}, BytesIO(b""))])
    monkeypatch.setattr(index, "_opener", opener)
    with pytest.raises(QdrantError): index.search_embedding([1, 0, 0])


def test_response_size_is_bounded(monkeypatch):
    index = make_index(); opener = Opener([Response(b" " * (2 * 1024 * 1024 + 1))]); monkeypatch.setattr(index, "_opener", opener)
    with pytest.raises(QdrantError): index.search_embedding([1, 0, 0])


def test_collection_creation_race_rechecks_and_validates_existing_schema(monkeypatch):
    index = make_index()
    conflict = urllib.error.HTTPError("http://127.0.0.1", 409, "conflict", {}, BytesIO(b""))
    existing = {"result": {"config": {"params": {"vectors": {"size": 3, "distance": "Cosine"}}}}}
    opener = Opener([Response(b"", 404), conflict, Response(json.dumps(existing).encode())])
    monkeypatch.setattr(index, "_opener", opener)
    index.ensure_collection()
    assert [request.get_method() for request, _ in opener.requests] == ["GET", "PUT", "GET"]

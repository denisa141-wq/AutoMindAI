"""Bounded Qdrant REST adapter for AutoMindAI's experimental memory service.

PostgreSQL remains canonical. Qdrant stores vectors plus minimal record references;
canonical memory text is never copied into Qdrant payloads.
"""
from __future__ import annotations

import json
import math
import urllib.error
import urllib.parse
import urllib.request
import uuid
from collections.abc import Callable, Sequence

_MAX_BODY = 2 * 1024 * 1024
_MAX_VECTOR_DIMENSIONS = 65536
_MAX_ID_BYTES = 64


class QdrantError(RuntimeError):
    pass


def _reject_duplicate_keys(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise QdrantError("Qdrant returned duplicate JSON object keys")
        result[key] = value
    return result


def _validate_vector(vector: Sequence[float]) -> list[float]:
    if not isinstance(vector, (list, tuple)) or not vector or len(vector) > _MAX_VECTOR_DIMENSIONS:
        raise ValueError("embedding dimensions are outside supported limits")
    result = []
    for value in vector:
        if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
            raise ValueError("embedding must contain finite numeric values")
        result.append(float(value))
    if not any(value != 0.0 for value in result):
        raise ValueError("zero vectors are not supported")
    return result


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


class QdrantMemoryIndex:
    """SemanticMemoryIndex implementation using Qdrant's REST API.

    `embed` must be the same versioned embedding provider used for queries.
    `metadata` is allowlisted; no raw content or arbitrary user payload is sent.
    """

    def __init__(self, endpoint: str, collection: str, dimensions: int,
                 embed: Callable[[str], Sequence[float]], *, api_key: str | None = None,
                 timeout_seconds: float = 5.0, provider_id: str = ""):
        if not isinstance(endpoint, str) or not endpoint.strip():
            raise ValueError("Qdrant endpoint is required")
        parsed = urllib.parse.urlsplit(endpoint.rstrip("/"))
        host = (parsed.hostname or "").lower()
        local = host in {"127.0.0.1", "localhost", "::1"}
        if parsed.scheme != "https" and not (parsed.scheme == "http" and local):
            raise ValueError("Qdrant requires HTTPS, except HTTP on loopback")
        if not host or parsed.username or parsed.password or parsed.query or parsed.fragment:
            raise ValueError("invalid Qdrant endpoint")
        if not isinstance(collection, str) or not collection or len(collection) > 128:
            raise ValueError("invalid Qdrant collection name")
        if isinstance(dimensions, bool) or not isinstance(dimensions, int) or not 1 <= dimensions <= _MAX_VECTOR_DIMENSIONS:
            raise ValueError("invalid embedding dimension")
        if not callable(embed):
            raise ValueError("embedding function is required")
        if not isinstance(timeout_seconds, (int, float)) or isinstance(timeout_seconds, bool) or not math.isfinite(timeout_seconds) or not 0.1 <= timeout_seconds <= 30:
            raise ValueError("timeout must be between 0.1 and 30 seconds")
        if api_key is not None and (not isinstance(api_key, str) or not api_key or "\r" in api_key or "\n" in api_key):
            raise ValueError("invalid Qdrant API key")
        if not isinstance(provider_id, str) or not provider_id.strip() or len(provider_id) > 128:
            raise ValueError("embedding provider id is required and must be at most 128 characters")
        self._base = endpoint.rstrip("/")
        self._collection = collection
        self._dimensions = dimensions
        self._embed = embed
        self._api_key = api_key
        self._timeout = float(timeout_seconds)
        self._provider_id = provider_id.strip()
        self._opener = urllib.request.build_opener(_NoRedirect())

    def _request(self, method: str, path: str, payload: dict | None = None):
        body = None if payload is None else json.dumps(payload, allow_nan=False, separators=(",", ":")).encode("utf-8")
        if body is not None and len(body) > _MAX_BODY:
            raise QdrantError("Qdrant request exceeds 2 MiB")
        headers = {"Accept": "application/json"}
        if body is not None:
            headers["Content-Type"] = "application/json"
        if self._api_key:
            headers["api-key"] = self._api_key
        request = urllib.request.Request(self._base + path, data=body, headers=headers, method=method)
        try:
            with self._opener.open(request, timeout=self._timeout) as response:
                status = response.status
                raw = response.read(_MAX_BODY + 1)
        except urllib.error.HTTPError as exc:
            status = exc.code
            raw = exc.read(_MAX_BODY + 1)
            if status in (404, 409):
                return status, None
            raise QdrantError(f"Qdrant HTTP error {status}") from None
        except (urllib.error.URLError, TimeoutError, OSError) as exc:
            raise QdrantError("Qdrant transport failed") from exc
        if len(raw) > _MAX_BODY:
            raise QdrantError("Qdrant response exceeds 2 MiB")
        if not raw:
            return status, None
        try:
            decoded = json.loads(raw.decode("utf-8", errors="strict"), object_pairs_hook=_reject_duplicate_keys,
                                 parse_constant=lambda value: (_ for _ in ()).throw(QdrantError("invalid JSON numeric constant")))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise QdrantError("Qdrant returned invalid JSON") from exc
        if not isinstance(decoded, dict):
            raise QdrantError("Qdrant response must be a JSON object")
        return status, decoded

    def ensure_collection(self) -> None:
        path = "/collections/" + urllib.parse.quote(self._collection, safe="")
        status, response = self._request("GET", path)
        if status == 404:
            status, response = self._request("PUT", path, {
                "vectors": {"size": self._dimensions, "distance": "Cosine"}
            })
            if status in (200, 201):
                return
            if status == 409:
                # Another worker may have created the collection after our GET.
                # Re-read and validate its schema instead of failing startup.
                status, response = self._request("GET", path)
            else:
                raise QdrantError("Qdrant collection creation failed")
        if status != 200 or not isinstance(response, dict):
            raise QdrantError("Qdrant collection inspection failed")
        result = response.get("result")
        params = result.get("config", {}).get("params", {}) if isinstance(result, dict) else {}
        vectors = params.get("vectors", {}) if isinstance(params, dict) else {}
        if not isinstance(vectors, dict) or vectors.get("size") != self._dimensions or vectors.get("distance") != "Cosine":
            raise QdrantError("existing Qdrant collection schema does not match configured dimensions/distance")

    @staticmethod
    def _point_id(memory_id: str) -> str:
        # Qdrant point IDs must be unsigned integers or UUIDs. Map arbitrary
        # domain IDs deterministically while retaining the canonical ID in payload.
        return str(uuid.uuid5(uuid.NAMESPACE_URL, "automindai-memory:" + memory_id))

    def upsert_embedding(self, memory_id: str, text: str, metadata: dict) -> None:
        if not isinstance(memory_id, str) or not memory_id or len(memory_id.encode("utf-8")) > _MAX_ID_BYTES:
            raise ValueError("invalid memory id")
        if not isinstance(text, str) or not text.strip() or len(text.encode("utf-8")) > 32768:
            raise ValueError("embedding text is empty or exceeds 32 KiB")
        vector = _validate_vector(self._embed(text))
        if len(vector) != self._dimensions:
            raise ValueError("embedding dimension differs from Qdrant collection")
        if not isinstance(metadata, dict):
            raise ValueError("metadata must be an object")
        payload = {"memory_id": memory_id, "embedding_provider_id": self._provider_id}
        for key in ("category", "source"):
            value = metadata.get(key)
            if isinstance(value, str) and len(value) <= 48:
                payload[key] = value
        importance = metadata.get("importance")
        if isinstance(importance, (int, float)) and not isinstance(importance, bool) and math.isfinite(importance) and 0 <= importance <= 1:
            payload["importance"] = float(importance)
        path = "/collections/" + urllib.parse.quote(self._collection, safe="") + "/points?wait=true"
        status, _ = self._request("PUT", path, {"points": [{"id": self._point_id(memory_id), "vector": vector, "payload": payload}]})
        if status not in (200, 201):
            raise QdrantError("Qdrant vector upsert failed")

    def search_embedding(self, vector: Sequence[float], limit: int = 10) -> list[str]:
        query = _validate_vector(vector)
        if len(query) != self._dimensions:
            raise ValueError("query embedding dimension differs from Qdrant collection")
        if isinstance(limit, bool) or not isinstance(limit, int):
            raise ValueError("limit must be an integer")
        limit = max(1, min(limit, 100))
        path = "/collections/" + urllib.parse.quote(self._collection, safe="") + "/points/search"
        payload = {"vector": query, "limit": limit, "with_payload": ["memory_id"],
                   "filter": {"must": [{"key": "embedding_provider_id", "match": {"value": self._provider_id}}]}}
        status, response = self._request("POST", path, payload)
        if status != 200 or not isinstance(response, dict):
            raise QdrantError("Qdrant vector search failed")
        result = response.get("result")
        if not isinstance(result, list) or len(result) > limit:
            raise QdrantError("Qdrant search response has an invalid result list")
        ids = []
        for hit in result:
            if not isinstance(hit, dict):
                raise QdrantError("Qdrant search hit is invalid")
            payload = hit.get("payload")
            memory_id = payload.get("memory_id") if isinstance(payload, dict) else None
            if isinstance(memory_id, str) and memory_id and len(memory_id.encode("utf-8")) <= _MAX_ID_BYTES:
                ids.append(memory_id)
        return ids

    def delete_embedding(self, memory_id: str) -> None:
        if not isinstance(memory_id, str) or not memory_id or len(memory_id.encode("utf-8")) > _MAX_ID_BYTES:
            raise ValueError("invalid memory id")
        path = "/collections/" + urllib.parse.quote(self._collection, safe="") + "/points/delete?wait=true"
        status, _ = self._request("POST", path, {"points": [self._point_id(memory_id)]})
        if status not in (200, 201):
            raise QdrantError("Qdrant vector deletion failed")

    def provider_id(self) -> str:
        return self._provider_id

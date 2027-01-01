from __future__ import annotations

import json
import secrets
from typing import Any

import httpx
from fastapi import FastAPI, Header, HTTPException
from starlette.responses import JSONResponse
from pydantic import BaseModel, ConfigDict, Field, field_validator

from .config import Settings


MAX_BODY_BYTES = 256 * 1024


class RequestBodyLimitMiddleware:
    def __init__(self, app, max_body_bytes: int = MAX_BODY_BYTES):
        self.app = app
        self.max_body_bytes = max_body_bytes

    async def __call__(self, scope, receive, send):
        if scope.get("type") != "http" or scope.get("path") == "/health":
            await self.app(scope, receive, send)
            return
        chunks = []
        total = 0
        while True:
            message = await receive()
            if message["type"] == "http.disconnect":
                return
            chunks.append(message)
            if message["type"] == "http.request":
                total += len(message.get("body", b""))
                if total > self.max_body_bytes:
                    response = JSONResponse({"detail": "request body exceeds 256 KiB limit"}, status_code=413)
                    await response(scope, receive, send)
                    return
                if not message.get("more_body", False):
                    break
        index = 0

        async def replay():
            nonlocal index
            if index < len(chunks):
                message = chunks[index]
                index += 1
                return message
            return await receive()

        await self.app(scope, replay, send)


class ChatMessage(BaseModel):
    model_config = ConfigDict(extra="forbid")
    role: str = Field(pattern=r"^(system|user|assistant)$")
    content: str = Field(min_length=1, max_length=40_000)


class ChatCompletionRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    model: str = Field(min_length=1, max_length=128)
    messages: list[ChatMessage] = Field(min_length=1, max_length=64)
    temperature: float = Field(default=0.7, ge=0, le=2, allow_inf_nan=False)
    max_tokens: int = Field(default=1024, ge=1, le=4096)
    stream: bool = False

    @field_validator("messages")
    @classmethod
    def message_text_is_bounded(cls, messages: list[ChatMessage]) -> list[ChatMessage]:
        if sum(len(item.content) for item in messages) > 48_000:
            raise ValueError("combined message content exceeds 48000 characters")
        return messages


def create_app(settings: Settings | None = None, transport: httpx.AsyncBaseTransport | None = None) -> FastAPI:
    config = settings or Settings.from_env()
    application = FastAPI(title="AutoMindAI Chat Gateway", version="0.1.0")
    application.add_middleware(RequestBodyLimitMiddleware)

    def authorize(value: str | None) -> None:
        if config.configuration_error() is not None:
            raise HTTPException(503, "Chat Gateway is not configured")
        if not value or not value.startswith("Bearer "):
            raise HTTPException(401, "Bearer token required", headers={"WWW-Authenticate": "Bearer"})
        supplied = value[7:]
        if not secrets.compare_digest(supplied.encode("utf-8"), config.token.encode("utf-8")):
            raise HTTPException(403, "Invalid bearer token")

    @application.get("/health")
    def health() -> dict[str, str]:
        return {"status": "ok", "service": "automindai-chat-gateway"}

    @application.get("/v1/status")
    def status(authorization: str | None = Header(default=None)) -> dict[str, Any]:
        authorize(authorization)
        return {
            "configured": True,
            "upstream_model": config.upstream_model,
            "streaming": False,
            "max_tokens": config.max_tokens,
        }

    @application.post("/v1/chat/completions")
    async def chat_completions(
        payload: ChatCompletionRequest,
        authorization: str | None = Header(default=None),
    ) -> dict[str, Any]:
        authorize(authorization)
        if payload.stream:
            raise HTTPException(400, "Streaming is not supported by this gateway yet")
        if payload.max_tokens > config.max_tokens:
            raise HTTPException(400, f"max_tokens exceeds server limit of {config.max_tokens}")

        body = {
            "model": config.upstream_model,
            "messages": [message.model_dump() for message in payload.messages],
            "temperature": payload.temperature,
            "max_tokens": payload.max_tokens,
            "stream": False,
        }
        headers = {
            "Authorization": f"Bearer {config.upstream_api_key}",
            "Content-Type": "application/json",
            "Accept": "application/json",
        }
        timeout = httpx.Timeout(config.timeout_seconds, connect=min(config.timeout_seconds, 10.0))
        try:
            async with httpx.AsyncClient(
                timeout=timeout,
                follow_redirects=False,
                transport=transport,
            ) as client:
                async with client.stream(
                    "POST",
                    f"{config.upstream_base_url}/chat/completions",
                    json=body,
                    headers=headers,
                ) as response:
                    if response.status_code < 200 or response.status_code >= 300:
                        raise HTTPException(502, f"Upstream chat provider returned HTTP {response.status_code}")
                    content_length = response.headers.get("content-length")
                    if content_length and content_length.isdigit() and int(content_length) > config.max_response_bytes:
                        raise HTTPException(502, "Upstream response exceeds gateway size limit")
                    chunks: list[bytes] = []
                    total = 0
                    async for chunk in response.aiter_bytes():
                        total += len(chunk)
                        if total > config.max_response_bytes:
                            raise HTTPException(502, "Upstream response exceeds gateway size limit")
                        chunks.append(chunk)
            result = json.loads(b"".join(chunks))
        except HTTPException:
            raise
        except httpx.TimeoutException as exc:
            raise HTTPException(504, "Upstream chat provider timed out") from exc
        except httpx.HTTPError as exc:
            raise HTTPException(502, "Unable to reach upstream chat provider") from exc
        except (json.JSONDecodeError, UnicodeDecodeError) as exc:
            raise HTTPException(502, "Upstream returned invalid JSON") from exc

        if not isinstance(result, dict) or not isinstance(result.get("choices"), list) or not result["choices"]:
            raise HTTPException(502, "Upstream returned an invalid Chat Completions response")
        first_choice = result["choices"][0]
        message = first_choice.get("message") if isinstance(first_choice, dict) else None
        content = message.get("content") if isinstance(message, dict) else None
        if not isinstance(content, str) or not content.strip():
            raise HTTPException(502, "Upstream returned no text assistant response")
        return result

    return application


app = create_app()

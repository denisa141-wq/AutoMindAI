from __future__ import annotations
import secrets
from fastapi import FastAPI, File, Form, Header, HTTPException, UploadFile
from fastapi.concurrency import run_in_threadpool
from fastapi.responses import Response
from pydantic import BaseModel, Field
from .config import settings
from .engines import SpeechEngines, EngineUnavailable

app = FastAPI(title="AutoMindAI Speech Gateway", version="0.4.0")
engines = SpeechEngines(settings)

class SpeechRequest(BaseModel):
    text: str = Field(min_length=1, max_length=settings.max_text_chars)
    speaker: str = Field(default="Ryan", pattern=r"^[A-Za-z0-9_.-]{1,64}$")
    language: str = Field(default="Russian", max_length=32)

def authorize(value: str | None):
    if not settings.api_token:
        raise HTTPException(503, "Speech gateway token is not configured")
    if not value or not value.startswith("Bearer "):
        raise HTTPException(401, "Bearer token required")
    supplied = value[7:]
    if not secrets.compare_digest(supplied.encode(), settings.api_token.encode()):
        raise HTTPException(403, "Invalid bearer token")

@app.get("/health")
def health():
    return {"status": "ok", "service": "automindai-speech-gateway"}

@app.get("/v1/status")
def status(authorization: str | None = Header(default=None)):
    authorize(authorization)
    return engines.status()

@app.post("/v1/audio/transcriptions")
async def transcriptions(
    file: UploadFile = File(...),
    language: str = Form(default="ru"),
    task: str = Form(default="transcribe"),
    authorization: str | None = Header(default=None),
):
    authorize(authorization)
    if task != "transcribe" or language not in {"ru", "en", "auto"}:
        raise HTTPException(400, "Unsupported language or task")
    if file.content_type not in {"audio/wav", "audio/x-wav", "application/octet-stream"}:
        raise HTTPException(415, "Expected WAV audio")
    data = await file.read(settings.max_audio_bytes + 1)
    if len(data) > settings.max_audio_bytes:
        raise HTTPException(413, "Audio payload too large")
    try:
        result = await run_in_threadpool(
            engines.transcribe, data, language=None if language == "auto" else language)
        return result
    except ValueError as exc:
        raise HTTPException(422, str(exc)) from exc
    except EngineUnavailable as exc:
        raise HTTPException(503, str(exc)) from exc

@app.post("/v1/audio/speech")
def speech(payload: SpeechRequest, authorization: str | None = Header(default=None)):
    authorize(authorization)
    try:
        wav = engines.synthesize_wav(payload.text, payload.speaker, payload.language)
        return Response(content=wav, media_type="audio/wav")
    except EngineUnavailable as exc:
        raise HTTPException(503, str(exc)) from exc

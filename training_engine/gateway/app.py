"""Loopback-only FastAPI gateway for isolated SFT/DPO training."""
from contextlib import asynccontextmanager, suppress
from pathlib import Path
import base64, hashlib, hmac, importlib.util, ipaddress, json, logging, math, os, re, shutil, stat, time, uuid

from fastapi import BackgroundTasks, FastAPI, HTTPException, Query, Request
from pydantic import AliasChoices, BaseModel, ConfigDict, Field, field_validator
from starlette.responses import JSONResponse
from filelock import FileLock, Timeout

from training_engine.data.recorder import ConversationRecorder
from training_engine.data.builder import DatasetValidator, validate_synthetic_manifest
from training_engine.data.leakage import assert_no_prompt_overlap
from training_engine.registry.checkpoint_manager import CheckpointManager

logger = logging.getLogger("automindai.training.gateway")
ROOT = Path(os.environ.get("AUTOMINDAI_TRAINING_ROOT", "./training-data")).expanduser().resolve()
EXPERIENCE, JOBS, DATASETS, OUTPUT, REGISTRY = (ROOT / name for name in
    ("experience", "jobs", "datasets", "output", "registry"))
for directory in (EXPERIENCE, JOBS, DATASETS, OUTPUT, REGISTRY):
    directory.mkdir(parents=True, exist_ok=True)

MAX_BODY = 1_048_576
_TRAINING_LOCK = FileLock(str(JOBS / ".training.lock"), timeout=0, thread_local=False)

class RequestBodyLimitMiddleware:
    def __init__(self, app, max_body_bytes=MAX_BODY):
        self.app, self.max_body_bytes = app, max_body_bytes

    async def __call__(self, scope, receive, send):
        if scope.get("type") != "http" or scope.get("path") == "/health":
            await self.app(scope, receive, send)
            return
        chunks, total = [], 0
        while True:
            message = await receive()
            if message["type"] == "http.disconnect":
                return
            chunks.append(message)
            if message["type"] == "http.request":
                total += len(message.get("body", b""))
                if total > self.max_body_bytes:
                    body = b'{"detail":"request body exceeds 1 MiB limit"}'
                    await send({"type":"http.response.start","status":413,
                        "headers":[(b"content-type",b"application/json"),
                                   (b"content-length",str(len(body)).encode("ascii"))]})
                    await send({"type":"http.response.body","body":body})
                    return
                if not message.get("more_body", False):
                    break
        index = 0
        async def replay():
            nonlocal index
            if index < len(chunks):
                message = chunks[index]; index += 1; return message
            return await receive()
        await self.app(scope, replay, send)

app = FastAPI(title="AutoMindAI Training Gateway", version="1.0.0")
app.add_middleware(RequestBodyLimitMiddleware)

@app.middleware("http")
async def restrict_access(request: Request, call_next):
    if request.url.path == "/health":
        return await call_next(request)
    configured = os.environ.get("AUTOMINDAI_API_KEY", "").strip()
    if configured:
        if len(configured) < 32:
            return JSONResponse({"detail":"server API key must contain at least 32 characters"}, status_code=503)
        if not hmac.compare_digest(request.headers.get("x-api-key", ""), configured):
            return JSONResponse({"detail":"authentication required"}, status_code=401,
                                headers={"WWW-Authenticate":"ApiKey"})
    else:
        host = request.client.host if request.client else ""
        try: loopback = ipaddress.ip_address(host).is_loopback
        except ValueError: loopback = False
        if not loopback:
            return JSONResponse({"detail":"gateway is loopback-only unless an API key is configured"}, status_code=403)
    return await call_next(request)

class RecordRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    user_input: str = Field(min_length=1, max_length=20000)
    assistant_output: str = Field(min_length=1, max_length=40000)
    system_prompt: str = Field(default="", max_length=12000)
    feedback: str | None = Field(default=None, max_length=500)
    consent: bool = False

class EditRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    prompt: str = Field(min_length=1, max_length=20000)
    original: str = Field(min_length=1, max_length=40000)
    edited: str = Field(min_length=1, max_length=40000)
    consent: bool = False

class TrainRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    mode: str = Field(pattern=r"^(sft|dpo)$")
    dataset_path: str = Field(min_length=1, max_length=4096)
    base_model: str = Field(default="Qwen/Qwen3-0.6B", min_length=3, max_length=4096)
    use_qlora: bool = False
    epochs: int = Field(default=1, ge=1, le=10)
    lr: float = Field(default=2e-4, gt=0, le=0.01, allow_inf_nan=False)
    lora_r: int = Field(default=16, ge=1, le=256)

    @field_validator("base_model")
    @classmethod
    def model_is_allowlisted(cls, value):
        allowed = {item.strip() for item in os.environ.get(
            "AUTOMINDAI_ALLOWED_MODELS", "Qwen/Qwen3-0.6B").split(",") if item.strip()}
        if value in allowed and re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*/[A-Za-z0-9][A-Za-z0-9._-]*", value):
            return value
        configured_root = os.environ.get("AUTOMINDAI_ALLOWED_LOCAL_MODEL_ROOT", "").strip()
        if configured_root:
            root = Path(configured_root).expanduser().resolve()
            candidate = Path(value).expanduser()
            if candidate.is_symlink():
                raise ValueError("local model directory must not be a symlink")
            try:
                resolved = candidate.resolve(strict=True)
                if resolved.is_relative_to(root) and resolved.is_dir() and (resolved / "config.json").is_file():
                    return str(resolved)
            except (OSError, RuntimeError):
                pass
        raise ValueError("base_model must be allowlisted or a local model directory inside AUTOMINDAI_ALLOWED_LOCAL_MODEL_ROOT")

class ApprovalRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    version: str = Field(min_length=1, max_length=64)
    signature: str = Field(min_length=1, max_length=256, validation_alias=AliasChoices("signature", "approval_id"))

def _atomic_json(path: Path, payload: dict):
    temp = path.with_name(f".{path.name}.{uuid.uuid4().hex}.tmp")
    try:
        with temp.open("x", encoding="utf-8") as stream:
            json.dump(payload, stream, ensure_ascii=False, indent=2, allow_nan=False)
            stream.flush(); os.fsync(stream.fileno())
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)

def _ml_ready(use_qlora: bool, mode: str = "sft"):
    required = ["torch", "transformers", "peft", "datasets", "accelerate"]
    if mode == "dpo": required.append("trl")
    missing = [name for name in required if importlib.util.find_spec(name) is None]
    if missing: return False, "missing ML packages: " + ", ".join(missing)
    try:
        import torch
    except Exception as exc:
        return False, f"ML runtime check failed: {type(exc).__name__}"
    if mode == "dpo":
        # Package discovery alone is insufficient: TRL 0.27-0.28 can
        # advertise a broken DPO import with Transformers >=5.3.
        try:
            from trl import DPOTrainer, DPOConfig  # noqa: F401
        except Exception as exc:
            return False, f"TRL DPO API unavailable: {type(exc).__name__}"
    try:
        if use_qlora and not torch.cuda.is_available():
            return False, "QLoRA requires CUDA; use_qlora=false for CPU training"
        if use_qlora and importlib.util.find_spec("bitsandbytes") is None:
            return False, "bitsandbytes is required for QLoRA"
        return True, ""
    except Exception as exc:
        return False, f"ML runtime check failed: {type(exc).__name__}"

def _safe_dataset_snapshot(raw_path: str, job_id: str, dataset_type: str) -> Path:
    supplied = Path(raw_path)
    if supplied.is_symlink() or supplied.name in ("", ".", ".."):
        raise ValueError("dataset must be a regular file directly inside datasets directory")
    if supplied.parent.resolve() != DATASETS.resolve():
        raise ValueError("dataset must be directly inside configured datasets directory")
    validate_synthetic_manifest(supplied, dataset_type)
    flags = os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_BINARY", 0)
    descriptor = os.open(str(supplied), flags)
    staged = JOBS / f"{job_id}.dataset.jsonl"
    try:
        source_info = os.fstat(descriptor)
        if not stat.S_ISREG(source_info.st_mode):
            raise ValueError("dataset must be a regular file")
        if source_info.st_size > DatasetValidator.MAX_DATASET_BYTES:
            raise ValueError("dataset exceeds 256 MiB gateway limit")
        target_fd = os.open(str(staged), os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600)
        with os.fdopen(descriptor, "rb", closefd=True) as source, os.fdopen(target_fd, "wb") as target:
            shutil.copyfileobj(source, target, length=1024 * 1024)
            target.flush(); os.fsync(target.fileno())
        staged_manifest = Path(str(staged) + ".manifest.json")
        source_manifest = Path(str(supplied) + ".manifest.json")
        manifest_source_fd = os.open(str(source_manifest), os.O_RDONLY | getattr(os, "O_NOFOLLOW", 0) | getattr(os, "O_BINARY", 0))
        try:
            manifest_info = os.fstat(manifest_source_fd)
            if not stat.S_ISREG(manifest_info.st_mode) or manifest_info.st_size > 65536:
                raise ValueError("dataset manifest must be a regular file no larger than 64 KiB")
            with os.fdopen(manifest_source_fd, "rb", closefd=True) as manifest_source:
                manifest_bytes = manifest_source.read()
        except Exception:
            with suppress(OSError): os.close(manifest_source_fd)
            raise
        manifest_fd = os.open(str(staged_manifest), os.O_WRONLY | os.O_CREAT | os.O_EXCL | getattr(os, "O_BINARY", 0), 0o600)
        with os.fdopen(manifest_fd, "wb") as manifest_stream:
            manifest_stream.write(manifest_bytes)
            manifest_stream.flush(); os.fsync(manifest_stream.fileno())
        validate_synthetic_manifest(staged, dataset_type)
        return staged
    except Exception:
        with suppress(OSError): os.close(descriptor)
        staged.unlink(missing_ok=True)
        Path(str(staged) + ".manifest.json").unlink(missing_ok=True)
        raise

def _recover_interrupted_jobs():
    recovered = 0
    for path in JOBS.glob("*.json"):
        if path.is_symlink() or not path.is_file() or not re.fullmatch(r"[a-f0-9]{16}\.json", path.name):
            continue
        try:
            state = json.loads(path.read_text(encoding="utf-8"))
            if isinstance(state, dict) and state.get("status") in {"queued", "running"}:
                state.update({"status":"failed", "error":"worker restarted before completion",
                              "finished_at":time.time(), "recovered":True})
                _atomic_json(path, state)
                staged = JOBS / f"{path.stem}.dataset.jsonl"
                staged.unlink(missing_ok=True)
                Path(str(staged) + ".manifest.json").unlink(missing_ok=True)
                recovered += 1
        except (OSError, json.JSONDecodeError, TypeError):
            logger.exception("Could not recover job state %s", path.name)
    return recovered

@asynccontextmanager
async def lifespan(application):
    acquired = False
    try:
        _TRAINING_LOCK.acquire(timeout=0); acquired = True
        _recover_interrupted_jobs()
    except Timeout:
        logger.info("Skipped recovery because another process owns the training lock")
    finally:
        if acquired: _TRAINING_LOCK.release()
    yield

app.router.lifespan_context = lifespan

@app.get("/health")
def health():
    cpu_ready, cpu_reason = _ml_ready(False)
    dpo_ready, dpo_reason = _ml_ready(False, "dpo")
    qlora_ready, qlora_reason = _ml_ready(True)
    return {"ok":True, "training_enabled":cpu_ready or qlora_ready,
            "cpu_training_enabled":cpu_ready, "dpo_cpu_training_enabled":dpo_ready,
            "qlora_enabled":qlora_ready, "reason":None if cpu_ready else cpu_reason,
            "dpo_reason":None if dpo_ready else dpo_reason,
            "qlora_reason":None if qlora_ready else qlora_reason}

def _capture_enabled():
    return os.environ.get("AUTOMINDAI_ENABLE_CONVERSATION_CAPTURE", "").strip().lower() in {"1", "true", "yes"}

@app.post("/record")
def record(req: RecordRequest):
    if not _capture_enabled():
        raise HTTPException(403, "conversation capture is disabled by configuration")
    if req.consent is not True:
        raise HTTPException(403, "explicit per-request consent is required")
    try:
        record_id = ConversationRecorder(EXPERIENCE / "conversations").record(
            req.user_input, req.assistant_output, req.feedback, req.system_prompt, consent=True)
    except (ValueError, PermissionError) as exc:
        raise HTTPException(400, str(exc)) from exc
    return {"id":record_id}

@app.post("/record/edit")
def record_edit(req: EditRequest):
    if not _capture_enabled():
        raise HTTPException(403, "conversation capture is disabled by configuration")
    if req.consent is not True:
        raise HTTPException(403, "explicit per-request consent is required")
    try:
        record_id = ConversationRecorder(EXPERIENCE / "conversations").record_edit(
            req.original, req.edited, req.prompt, consent=True)
    except (ValueError, PermissionError) as exc:
        raise HTTPException(400, str(exc)) from exc
    return {"id":record_id}

@app.post("/train")
def start_training(req: TrainRequest, background: BackgroundTasks):
    job_id = uuid.uuid4().hex[:16]
    try:
        staged = _safe_dataset_snapshot(req.dataset_path, job_id, req.mode)
    except (OSError, ValueError) as exc:
        staged_path = JOBS / f"{job_id}.dataset.jsonl"
        staged_path.unlink(missing_ok=True)
        Path(str(staged_path) + ".manifest.json").unlink(missing_ok=True)
        raise HTTPException(400, str(exc)) from exc
    ready, reason = _ml_ready(req.use_qlora, req.mode)
    if not ready:
        staged.unlink(missing_ok=True)
        Path(str(staged) + ".manifest.json").unlink(missing_ok=True)
        raise HTTPException(503, "training runtime unavailable: " + reason)
    try:
        _TRAINING_LOCK.acquire(timeout=0)
    except Timeout:
        staged.unlink(missing_ok=True)
        Path(str(staged) + ".manifest.json").unlink(missing_ok=True)
        raise HTTPException(429, "another training job is running")
    try:
        _atomic_json(JOBS / f"{job_id}.json", {"job_id":job_id, "status":"queued", "created_at":time.time()})
        request_copy = req.model_copy(update={"dataset_path":str(staged)})
        background.add_task(_run_job, job_id, request_copy)
    except Exception:
        staged.unlink(missing_ok=True)
        Path(str(staged) + ".manifest.json").unlink(missing_ok=True)
        _TRAINING_LOCK.release()
        raise
    return {"job_id":job_id, "status":"queued"}

def _run_job(job_id: str, request: TrainRequest):
    state = {"job_id":job_id, "status":"running", "progress":0, "started_at":time.time()}
    try:
        _atomic_json(JOBS / f"{job_id}.json", state)
        holdout_file = DATASETS / "eval.jsonl"
        if holdout_file.is_symlink() or not holdout_file.is_file():
            raise RuntimeError("independent synthetic datasets/eval.jsonl holdout is required; candidate registration is blocked")
        validate_synthetic_manifest(holdout_file)
        training_digest = hashlib.sha256(Path(request.dataset_path).read_bytes()).digest()
        holdout_bytes = holdout_file.read_bytes()
        holdout_digest = hashlib.sha256(holdout_bytes).hexdigest()
        if training_digest == bytes.fromhex(holdout_digest):
            raise RuntimeError("training and holdout datasets must be independent")
        holdout_rows = [json.loads(line) for line in holdout_bytes.decode("utf-8").splitlines() if line.strip()]
        # Disjointness is prompt-level for both SFT and DPO. Comparing
        # input/output pairs would miss the same question with a different answer.
        assert_no_prompt_overlap(
            Path(request.dataset_path),
            holdout_rows,
            training_prompt_key="input" if request.mode == "sft" else "prompt",
        )
        eval_rows = holdout_rows
        max_regression = float(os.environ.get("AUTOMINDAI_MAX_HOLDOUT_REGRESSION", "0.05"))
        if not math.isfinite(max_regression) or not 0 <= max_regression <= 1:
            raise RuntimeError("AUTOMINDAI_MAX_HOLDOUT_REGRESSION must be finite and between 0 and 1")
        from training_engine.eval.evaluator import evaluate
        baseline_loss = evaluate(request.base_model, None, eval_rows)
        state.update({"progress":10, "status":"running"})
        _atomic_json(JOBS / f"{job_id}.json", state)
        if request.mode == "sft":
            from training_engine.trainers.sft_trainer import train_lora
            adapter = train_lora(request.dataset_path, str(OUTPUT / job_id), request.use_qlora,
                request.base_model, request.epochs, request.lr, request.lora_r)
        else:
            from training_engine.trainers.dpo_trainer import train_dpo
            adapter = train_dpo(request.dataset_path, str(OUTPUT / job_id), request.use_qlora, request.base_model, epochs=request.epochs, lr=request.lr, lora_r=request.lora_r)
        state.update({"progress":85, "status":"running"})
        _atomic_json(JOBS / f"{job_id}.json", state)
        candidate_loss = evaluate(request.base_model, adapter, eval_rows)
        if candidate_loss > baseline_loss + max_regression:
            raise RuntimeError(f"candidate rejected by holdout gate: loss {baseline_loss:.6f} -> {candidate_loss:.6f}")
        report_path = Path(adapter) / "training_verify.json"
        metrics = json.loads(report_path.read_text(encoding="utf-8")) if report_path.is_file() else {"mode":request.mode}
        metrics.update({"holdout_loss_before":baseline_loss, "holdout_loss_after":candidate_loss,
                        "holdout_sha256":holdout_digest, "holdout_rows":len(holdout_rows),
                        "promotion_state":"candidate_pending_creator_approval"})
        version = CheckpointManager(REGISTRY).register(Path(adapter), metrics, request.base_model)
        state.update({"status":"done", "progress":100, "version":version, "candidate":True,
                      "holdout_passed":True, "finished_at":time.time()})
    except Exception as exc:
        logger.exception("Training job %s failed", job_id)
        state.update({"status":"failed", "error":f"{type(exc).__name__}: training/evaluation failed; inspect server logs",
                      "finished_at":time.time()})
    finally:
        with suppress(Exception): _atomic_json(JOBS / f"{job_id}.json", state)
        staged = Path(request.dataset_path)
        if staged.parent.resolve() == JOBS.resolve() and staged.name == f"{job_id}.dataset.jsonl":
            staged.unlink(missing_ok=True)
            Path(str(staged) + ".manifest.json").unlink(missing_ok=True)
        with suppress(Exception): _TRAINING_LOCK.release()

@app.get("/jobs/{job_id}")
def get_job(job_id: str):
    if not re.fullmatch(r"[a-f0-9]{16}", job_id): raise HTTPException(400, "invalid job id")
    path = JOBS / f"{job_id}.json"
    if path.is_symlink() or not path.is_file(): raise HTTPException(404, "job not found")
    try: state = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise HTTPException(500, "job state is temporarily unavailable") from exc
    if not isinstance(state, dict): raise HTTPException(500, "job state is invalid")
    return state

@app.get("/datasets")
def list_training_datasets():
    """List only validated synthetic training sets; never expose the evaluation holdout."""
    root = DATASETS
    if root.is_symlink() or not root.is_dir():
        return {"datasets": []}

    entries = []
    try:
        candidates = sorted(root.iterdir(), key=lambda item: item.name.casefold())
    except OSError as exc:
        raise HTTPException(500, "training datasets are temporarily unavailable") from exc

    for path in candidates:
        if path.name.casefold() == "eval.jsonl" or path.suffix.lower() != ".jsonl":
            continue
        if path.is_symlink() or not path.is_file():
            continue

        for dataset_type in ("sft", "dpo"):
            try:
                manifest = validate_synthetic_manifest(path, dataset_type)
                size_bytes = path.stat(follow_symlinks=False).st_size
            except (OSError, ValueError):
                continue
            entries.append({
                "name": path.name,
                "type": dataset_type,
                "path": str(path.resolve()),
                "record_count": manifest["record_count"],
                "size_bytes": size_bytes,
                "sha256": manifest["dataset_sha256"],
            })
            break

    return {"datasets": entries}


@app.get("/registry/versions")
def versions():
    return {"versions":CheckpointManager(REGISTRY).list_versions()}

def _checkpoint_manager():
    configured_key = os.environ.get("AUTOMINDAI_OWNER_APPROVAL_PUBLIC_KEY", "").strip()
    if not configured_key:
        raise HTTPException(503, "owner approval public key is not configured; model activation is disabled")
    return CheckpointManager(REGISTRY, approval_public_key=Path(configured_key).expanduser())


@app.get("/registry/{version}/approval-request")
def get_approval_request(version: str, action: str = Query(default="activate")):
    """Return the exact candidate-bound payload for an owner to sign offline."""
    try:
        payload = CheckpointManager(REGISTRY).approval_request(version, action)
        return {
            "version": version,
            "action": action,
            "encoding": "base64",
            "payload": base64.b64encode(payload).decode("ascii"),
        }
    except ValueError as exc:
        raise HTTPException(400, str(exc)) from exc
    except RuntimeError as exc:
        raise HTTPException(409, str(exc)) from exc


@app.post("/registry/activate")
def activate(req: ApprovalRequest):
    try:
        path = _checkpoint_manager().activate(req.version, req.signature)
        return {"active":path, "version":req.version}
    except HTTPException:
        raise
    except PermissionError as exc: raise HTTPException(403, str(exc)) from exc
    except ValueError as exc: raise HTTPException(404, str(exc)) from exc
    except RuntimeError as exc: raise HTTPException(409, str(exc)) from exc


@app.post("/registry/rollback")
def rollback(req: ApprovalRequest):
    try:
        path = _checkpoint_manager().rollback(req.version, req.signature)
        return {"active":path, "version":req.version}
    except HTTPException:
        raise
    except PermissionError as exc: raise HTTPException(403, str(exc)) from exc
    except ValueError as exc: raise HTTPException(404, str(exc)) from exc
    except RuntimeError as exc: raise HTTPException(409, str(exc)) from exc

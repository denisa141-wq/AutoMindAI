# AutoMindAI Training Engine — integration status

The supplied backup has been integrated as a separate Python training plane, with a Qt/C++20 loopback adapter. The portable C++ core does not link PyTorch, Transformers, PEFT or TRL.

## Runtime contract

- Qt adapter: `TrainingOrchestrator` submits SFT/DPO requests to `POST /train` and polls `GET /jobs/{job_id}`.
- Gateway: FastAPI, loopback-only unless a strong `AUTOMINDAI_API_KEY` is configured.
- Dataset paths must resolve to a regular file directly under the configured `datasets` directory. The gateway snapshots and revalidates the bytes before training.
- CPU SFT is the default. QLoRA is explicit opt-in and requires CUDA and bitsandbytes.
- Conversation capture is disabled unless `AUTOMINDAI_ENABLE_CONVERSATION_CAPTURE=1`; each request still requires explicit consent.
- PII minimization includes email, phone, VIN-like identifiers and common secret assignments. This is heuristic, not a guarantee; only synthetic training data is accepted by default policy.
- Checkpoint registration creates a candidate only. It never switches the active model automatically. Activation and rollback require an externally configured approval token and matching approval ID.
- Candidate files receive SHA-256 manifests; symlinks and special files are rejected. Registration never updates `active.json`.

## Compatibility and preservation

The old provider-neutral C++ `ITrainingGateway` contract remains available for source compatibility and is still disabled by default. The new optional Qt adapter is a separate target and does not add Qt or ML dependencies to `automind_core`. Existing BackgroundJobService, memory, voice, avatar, MHR-126, Legacy-66 and Unreal modules are not replaced by this Python package.

## Not yet verified

CI validates Python contracts and the Qt adapter contract. It does not prove that a real Qwen model trained successfully. A real SFT/DPO run requires ML dependencies, model weights, adequate memory/GPU and explicit operator approval. UE5.6 Editor/runtime is intentionally SKIPPED.

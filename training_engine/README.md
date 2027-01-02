# AutoMindAI Training Engine

The Python service is an isolated training plane. The desktop C++ runtime remains independent of PyTorch and does not load trainer code into its process. The optional Qt adapter talks only to a loopback gateway.

## Install

```bash
python -m venv .venv
. .venv/bin/activate
pip install -r training_engine/requirements-ml.txt
# Optional, only on a CUDA-enabled Linux host with a supported NVIDIA runtime:
pip install -r training_engine/requirements-qlora.txt
# The ML requirements pin the supported floor to TRL >=0.29.1 and Transformers >=5.3.0.
```

Run the service from the repository root with `python -m uvicorn training_engine.gateway.app:app --host 127.0.0.1 --port 8765`. For remote access, configure a strong `AUTOMINDAI_API_KEY` and deploy behind a separately managed TLS reverse proxy; the C++ desktop adapter intentionally rejects non-loopback URLs.

Conversation capture is disabled unless `AUTOMINDAI_ENABLE_CONVERSATION_CAPTURE=1`; each record still requires explicit per-request consent. The gateway accepts only datasets with a matching synthetic provenance sidecar produced by an allowlisted offline importer (canonical Agent Lightning validator for SFT fixtures; fixed fictional fixture factory for DPO). Conversation-recording and manually built datasets are marked unverified and are rejected by the training endpoint. Only allowlisted model IDs or local model directories containing `config.json` under `AUTOMINDAI_ALLOWED_LOCAL_MODEL_ROOT` are accepted. The default Hugging Face model ID is `Qwen/Qwen3-0.6B`, matching the Android Qwen3 0.6B model family; the Android gateway panel defaults to the server-local `/models/Qwen3-0.6B` directory. CPU SFT is the default; QLoRA is opt-in and requires CUDA plus bitsandbytes. DPO readiness checks import the actual TRL DPOTrainer/DPOConfig API rather than only package presence; TRL 0.27–0.28 is incompatible with Transformers 5.3+ when the optional Weave package is absent.

Every run requires a separate, independently maintained holdout: SFT uses `datasets/eval.jsonl` with `instruction/input/output` rows; DPO uses `datasets/eval_dpo.jsonl` with `prompt/chosen/rejected` preference pairs. Each holdout has its own synthetic-provenance sidecar. The gateway compares response-token loss for SFT and pairwise preference loss/accuracy for DPO, and refuses candidate registration when the configured regression threshold is exceeded. Before evaluation, the gateway rejects prompt overlap between training and holdout data for both SFT and DPO (Unicode NFKC, case and whitespace normalized; response text is not used to decide disjointness). `GET /datasets` lists only datasets whose content hashes and provenance sidecars validate. The JSONL splitter keeps repeated normalized prompts together even when they originate from different conversation IDs, preventing the same prompt from crossing train/validation/test boundaries. Completed runs that pass the holdout gate are registered as **candidates**. They do not become active automatically. Activation/rollback requires an Ed25519 signature from the owner. Generate the encrypted private key on a trusted offline owner machine with `generate_keys(...)`; keep that private key off the training host and deploy only the public key. Configure the training host with `AUTOMINDAI_OWNER_APPROVAL_PUBLIC_KEY=/secure/path/owner-public.pem`. If this variable is missing, activation and rollback are disabled. The authenticated endpoint `GET /registry/{version}/approval-request?action=activate|rollback` returns the exact candidate-bound payload in base64. Sign the decoded payload offline with the owner private key, then send the resulting base64 signature in `POST /registry/activate` or `POST /registry/rollback` as `{"version":"...","signature":"..."}`. The signature is bound to the action, candidate version and SHA-256 manifest digest; modifying candidate contents invalidates it. The legacy JSON field name `approval_id` is accepted as an alias, but its value must now be a valid Ed25519 signature. The service never changes production prompts, memory, avatar assets, skeleton or skin weights. The `/health` response reports `dpo_cpu_training_enabled` separately from SFT readiness. The Android panel can list validated datasets, submit SFT/DPO jobs, monitor the job ID and request owner-approval payloads. The owner signs the payload offline; the private key is never entered into Android or copied to the gateway. Registry activation affects the gateway registry only; it does not silently replace the Android app's bundled model.

Create the key pair only on a trusted offline owner machine (the password prompt is not echoed):

```bash
python -c 'from getpass import getpass; from pathlib import Path; from training_engine.approval import generate_keys; generate_keys(Path("owner-private.pem"), Path("owner-public.pem"), getpass("Private-key password: ").encode())'
```

Copy only `owner-public.pem` to the training host. To sign a returned approval payload offline, pass its base64 value to:

```bash
python -c 'import base64; from getpass import getpass; from pathlib import Path; from training_engine.approval import sign; print(sign(Path("owner-private.pem"), getpass("Private-key password: ").encode(), base64.b64decode(input("Approval payload (base64): "), validate=True)))'
```

The private key must not be copied to the gateway host, committed to Git, or included in a backup uploaded to the training service.

Contract tests and small CPU smoke runs validate that the trainers execute and modify LoRA tensors; they do not prove model quality or authorize production activation. Before enabling production workflows, run representative held-out evaluations on the target hardware and obtain a fresh owner signature for the exact candidate manifest.


For the optional container profile, set a strong `AUTOMINDAI_API_KEY`, set `AUTOMINDAI_MODELS_ROOT` to a directory containing permitted local models (for example `Qwen3-0.6B`), ensure the mounted training-data directory is writable by UID 10001, and run `docker compose -f training_engine/docker-compose.yml up --build`. The published host port is bound to 127.0.0.1 only; expose it remotely only through a separately managed HTTPS reverse proxy. Hub access is disabled inside the container; use permitted local model directories mounted read-only under `/models`. The container image installs the CPU ML runtime by default, so `/health` can report genuine SFT/DPO readiness. Set `AUTOMINDAI_INSTALL_QLORA=1` only when building for a CUDA-capable NVIDIA host, then rebuild the image. QLoRA remains unavailable on CPU-only machines.

## Synthetic SFT data

Generate disjoint synthetic source ranges (the holdout range must not overlap the training range):

```bash
python tools/learning/agent_lightning/synthetic_trajectory_factory.py training-data/source-train.jsonl --count 100 --start-index 0
python tools/learning/agent_lightning/synthetic_trajectory_factory.py training-data/source-eval.jsonl --count 20 --start-index 10000
python -c "from pathlib import Path; from training_engine.data.synthetic_import import import_synthetic_jsonl; import_synthetic_jsonl(Path('training-data/source-train.jsonl'), Path('training-data/datasets'), 'train.jsonl'); import_synthetic_jsonl(Path('training-data/source-eval.jsonl'), Path('training-data/datasets'), 'eval.jsonl')"
```

For DPO train and holdout sets, use different synthetic fixture ranges:

```bash
python -c "from pathlib import Path; from training_engine.data.synthetic_import import build_synthetic_dpo_fixture; root=Path('training-data/datasets'); build_synthetic_dpo_fixture(root, 'dpo.jsonl', start_index=0); build_synthetic_dpo_fixture(root, 'eval_dpo.jsonl', start_index=10000)"
```

The DPO holdout is not shown in Android's training-dataset selector. The generated pairs are fictional fixtures, not real user preferences or proof of model quality.

## Learning from rated conversations (opt-in)

Set `AUTOMINDAI_ENABLE_CONVERSATION_CAPTURE=1` and `AUTOMINDAI_ALLOW_CONSENTED_DATA=1`. `POST /datasets/from-feedback` writes `feedback_sft.jsonl` (answers rated good) and `feedback_dpo.jsonl` (user corrections) from consented records. Training, the holdout gate and owner signatures work as before. `POST /registry/deactivate` with version `base` (signed) returns to the model without an adapter. Every signature is valid for one change only.

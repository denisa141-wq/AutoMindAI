# AutoMindAI Training Engine

The Python service is an isolated training plane. The desktop C++ runtime remains independent of PyTorch and does not load trainer code into its process. The optional Qt adapter talks only to a loopback gateway.

## Install

```bash
python -m venv .venv
. .venv/bin/activate
pip install -r training_engine/requirements.txt
pip install -r training_engine/requirements-ml.txt  # only on a training host
# The ML requirements intentionally select TRL >=0.29.0 and Transformers >=4.56.2.
```

Run the service from the repository root with `python -m uvicorn training_engine.gateway.app:app --host 127.0.0.1 --port 8765`. For remote access, configure a strong `AUTOMINDAI_API_KEY` and deploy behind a separately managed TLS reverse proxy; the C++ desktop adapter intentionally rejects non-loopback URLs.

Conversation capture is disabled unless `AUTOMINDAI_ENABLE_CONVERSATION_CAPTURE=1`; each record still requires explicit per-request consent. The gateway accepts only datasets with a matching synthetic provenance sidecar produced by an allowlisted offline importer (canonical Agent Lightning validator for SFT fixtures; fixed fictional fixture factory for DPO). Conversation-recording and manually built datasets are marked unverified and are rejected by the training endpoint. Only allowlisted model IDs or local model directories containing `config.json` under `AUTOMINDAI_ALLOWED_LOCAL_MODEL_ROOT` are accepted. The default training base model is `Qwen/Qwen3-0.6B`, matching the Android local Qwen3 0.6B model family; set `AUTOMINDAI_ALLOWED_MODELS` explicitly when deploying a different model. CPU SFT is the default; QLoRA is opt-in and requires CUDA plus bitsandbytes. DPO readiness checks import the actual TRL DPOTrainer/DPOConfig API rather than only package presence; TRL 0.27–0.28 is incompatible with Transformers 5.3+ when the optional Weave package is absent.

Every run requires a separate, independently maintained `datasets/eval.jsonl` holdout file. The gateway compares base-model and candidate loss on that holdout and refuses candidate registration when the configured regression threshold is exceeded. Before evaluation, the gateway rejects prompt overlap between training and holdout data for both SFT and DPO (Unicode NFKC, case and whitespace normalized; response text is not used to decide disjointness). The JSONL splitter keeps repeated normalized prompts together even when they originate from different conversation IDs, preventing the same prompt from crossing train/validation/test boundaries. Completed runs that pass the holdout gate are registered as **candidates**. They do not become active automatically. Activation/rollback requires an Ed25519 signature from the owner. Generate the encrypted private key on a trusted offline owner machine with `generate_keys(...)`; keep that private key off the training host and deploy only the public key. Configure the training host with `AUTOMINDAI_OWNER_APPROVAL_PUBLIC_KEY=/secure/path/owner-public.pem`. If this variable is missing, activation and rollback are disabled. The authenticated endpoint `GET /registry/{version}/approval-request?action=activate|rollback` returns the exact candidate-bound payload in base64. Sign the decoded payload offline with the owner private key, then send the resulting base64 signature in `POST /registry/activate` or `POST /registry/rollback` as `{"version":"...","signature":"..."}`. The signature is bound to the action, candidate version and SHA-256 manifest digest; modifying candidate contents invalidates it. The legacy JSON field name `approval_id` is accepted as an alias, but its value must now be a valid Ed25519 signature. The service never changes production prompts, memory, avatar assets, skeleton or skin weights. The /health response reports dpo_cpu_training_enabled separately from SFT readiness.

Create the key pair only on a trusted offline owner machine (the password prompt is not echoed):

```bash
python -c 'from getpass import getpass; from pathlib import Path; from training_engine.approval import generate_keys; generate_keys(Path("owner-private.pem"), Path("owner-public.pem"), getpass("Private-key password: ").encode())'
```

Copy only `owner-public.pem` to the training host. To sign a returned approval payload offline, pass its base64 value to:

```bash
python -c 'import base64; from getpass import getpass; from pathlib import Path; from training_engine.approval import sign; print(sign(Path("owner-private.pem"), getpass("Private-key password: ").encode(), base64.b64decode(input("Approval payload (base64): "), validate=True)))'
```

The private key must not be copied to the gateway host, committed to Git, or included in a backup uploaded to the training service.

This service is not proof of a production training run. Install ML dependencies, provide a permitted local/model-cache source, and execute a separately approved run to validate real training hardware.


For the optional container profile, set a strong `AUTOMINDAI_API_KEY`, ensure the mounted training-data directory is writable by UID 10001, and run `docker compose -f training_engine/docker-compose.yml up --build`. The published host port is bound to 127.0.0.1 only. The container image installs the gateway dependencies; install the separate ML dependencies in a dedicated training image/host before expecting SFT/DPO readiness.

## Synthetic SFT data

Generate disjoint synthetic source ranges (the holdout range must not overlap the training range):

```bash
python tools/learning/agent_lightning/synthetic_trajectory_factory.py training-data/source-train.jsonl --count 100 --start-index 0
python tools/learning/agent_lightning/synthetic_trajectory_factory.py training-data/source-eval.jsonl --count 20 --start-index 10000
python -c "from pathlib import Path; from training_engine.data.synthetic_import import import_synthetic_jsonl; import_synthetic_jsonl(Path('training-data/source-train.jsonl'), Path('training-data/datasets'), 'train.jsonl'); import_synthetic_jsonl(Path('training-data/source-eval.jsonl'), Path('training-data/datasets'), 'eval.jsonl')"
```

For DPO contract smoke data, use `build_synthetic_dpo_fixture(Path('training-data/datasets'))`; the generated preference pairs are fictional fixtures, not a trained model result.

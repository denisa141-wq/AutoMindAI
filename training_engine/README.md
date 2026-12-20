# AutoMindAI Training Engine

The Python service is an isolated training plane. The desktop C++ runtime remains independent of PyTorch and does not load trainer code into its process. The optional Qt adapter talks only to a loopback gateway.

## Install

```bash
python -m venv .venv
. .venv/bin/activate
pip install -r training_engine/requirements.txt
pip install -r training_engine/requirements-ml.txt  # only on a training host
```

Run the service from the repository root with `python -m uvicorn training_engine.gateway.app:app --host 127.0.0.1 --port 8765`. For remote access, configure a strong `AUTOMINDAI_API_KEY` and deploy behind a separately managed TLS reverse proxy; the C++ desktop adapter intentionally rejects non-loopback URLs.

Conversation capture is disabled unless `AUTOMINDAI_ENABLE_CONVERSATION_CAPTURE=1`; each record still requires explicit per-request consent. Synthetic datasets can be built offline and submitted without enabling capture. Only allowlisted model IDs are accepted. CPU SFT is the default; QLoRA is opt-in and requires CUDA plus bitsandbytes.

Every run requires a separate, independently maintained `datasets/eval.jsonl` holdout file. The gateway compares base-model and candidate loss on that holdout and refuses candidate registration when the configured regression threshold is exceeded. Completed runs that pass the holdout gate are registered as **candidates**. They do not become active automatically. Activation/rollback requires an externally provisioned `AUTOMINDAI_MODEL_ACTIVATION_APPROVAL` token and a matching approval ID. The service never changes production prompts, memory, avatar assets, skeleton or skin weights.

This service is not proof of a production training run. Install ML dependencies, provide a permitted local/model-cache source, and execute a separately approved run to validate real training hardware.


For the optional container profile, set a strong `AUTOMINDAI_API_KEY`, ensure the mounted training-data directory is writable by UID 10001, and run `docker compose -f training_engine/docker-compose.yml up --build`. The published host port is bound to 127.0.0.1 only. The container image installs the gateway dependencies; install the separate ML dependencies in a dedicated training image/host before expecting SFT/DPO readiness.

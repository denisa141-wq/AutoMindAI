# Android Training Engine integration

Android now contains a user-facing SFT/DPO workflow for an optional, separately provisioned Training Gateway.

Implemented:
- Store the gateway URL and an independent API key; remote endpoints must use HTTPS, HTTP is allowed only for loopback development, and redirects are disabled.
- Read /health, /registry/versions, and /datasets.
- The gateway exposes only server-side synthetic datasets whose provenance manifest and SHA-256 validate. Symlinks, invalid datasets, non-allowlisted sources, and the independent eval.jsonl holdout are excluded from the selectable list.
- Submit SFT/DPO jobs through /train using only a dataset returned by the authenticated dataset listing.
- Persist the most recent opaque job ID and query /jobs/{id} for state, progress, candidate version, holdout result, and failure status.
- The mobile client does not upload Android conversation history or model weights. Training runs on the configured training host.
- SFT/DPO uses the same Qwen3 0.6B base family as Android by default; the gateway still enforces its explicit model allowlist.
- A completed job creates a candidate only. Model activation and rollback still require an owner signature over the exact candidate snapshot. Android does not silently activate or install new weights.
- The default Android chat/inference path remains local-first and does not require the Training Gateway.

Server-side safeguards retained:
- Explicit consent is required before conversation capture is enabled.
- SFT/DPO training accepts only allowlisted synthetic datasets with matching provenance and content hashes.
- An independent evaluation holdout is required; prompt overlap is rejected.
- Candidate quality is checked against the baseline before registry registration.
- Owner-signed activation and rollback are disabled when the owner's public key is not configured.

Remaining work before calling the training and model-update feature complete:
1. Add a consent-based dataset transfer/selection workflow and a safe Android upload format.
2. Provision and verify the actual Training Gateway, ML dependencies, model cache, dataset manifests, and independent holdout on a training host.
3. Add a user-controlled offline signing flow for candidate approval and rollback.
4. Define and verify an Android-compatible GGUF/adapter package format and atomic install/rollback path. The current Android Qwen downloader only verifies its pinned Qwen3 GGUF and is not a generic trained-weight installer.
5. Keep on-device training separate from gateway training; do not mark it available until a real device-side trainer and hardware tests exist.

Validation must include Python gateway tests, Android unit tests, APK build/lint, and a live authenticated gateway run with a test dataset. No production training job is started by build tests.

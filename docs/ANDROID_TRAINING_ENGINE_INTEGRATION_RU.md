# Android Training Engine integration

The Android app contains a Training Engine panel. It saves the gateway URL and independent API key, reads `/health`, validated `/datasets` and `/registry/versions`, submits SFT/DPO jobs, and monitors job status. It can request a candidate-bound owner-approval payload and send a signature created offline.

Security and operating boundaries:
- Remote gateway URLs must use HTTPS. HTTP is accepted only for loopback development.
- The API key is stored using a dedicated Android Keystore alias, separate from chat, speech and memory credentials.
- Redirects are disabled by the HTTP client.
- The panel selects only datasets returned by the authenticated gateway's provenance-validated `/datasets` endpoint. It submits a job using the server-side dataset path; it does not upload Android conversations implicitly.
- SFT/DPO training remains on a separately provisioned training host. This change does not claim that PyTorch/Transformers training runs on the phone.
- The default Android chat/inference path remains local-first and does not require the Training Gateway.

Remaining work before calling the full model lifecycle complete:
1. Run representative SFT/DPO jobs on the production training host with independent real-world holdouts; current server smoke runs use synthetic fixtures.
2. Configure and test the HTTPS reverse proxy and gateway credentials on the user's actual server.
3. Define and verify an Android-compatible adapter/weight package format, signature verification, atomic install and rollback path.
4. Keep on-device training separate from gateway training; do not mark it available until a real device-side trainer and hardware tests exist.

Validation on 2027-01-02:
- Training Engine Python contract suite: 83 passed, 5 subtests passed. The two remaining warnings are from SWIG test dependencies.
- Local Qwen3-0.6B CPU SFT and DPO jobs completed through the FastAPI `/train` endpoint, each with a separate synthetic holdout, passed loss/accuracy gates, and registered a candidate without activating it.
- SFT smoke: 12 train rows, one epoch; independent holdout loss improved from 2.73685 to 2.72258.
- DPO smoke: 3 preference pairs, one epoch; independent holdout loss improved from 2.10681 to 2.09812, with pairwise accuracy unchanged at 0.0 on this deliberately tiny fixture.
- QLoRA is correctly unavailable on this CPU-only host. No CUDA training was attempted.
- Android Gradle/emulator compilation has not run on this host because it has no JDK or Android SDK. The PR's Android instrumentation workflow must pass before merge. Physical-device installation and live remote HTTPS gateway calls have not yet been performed.


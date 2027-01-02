# AutoMindAI Speech Gateway (0.4.0)

This service implements the Android contract:
- `POST /v1/audio/transcriptions` — mono PCM16/16 kHz WAV, Faster-Whisper, Russian by default.
- `POST /v1/audio/speech` — Qwen3-TTS 1.7B CustomVoice, returns WAV.
- `GET /health` — liveness only.
- `GET /v1/status` — authenticated model-load status.

## Important hardware gate

The previously inspected AutoMindAI server is Ubuntu ARM64. Do not assume it can run Qwen3-TTS 1.7B efficiently. The default configuration deliberately selects `cuda:0`; on a host without compatible NVIDIA CUDA hardware TTS remains unavailable rather than silently claiming success. CPU mode requires explicit `ALLOW_CPU_TTS=true` after capacity testing. Qwen's official quickstart uses `Qwen3TTSModel.from_pretrained`, `generate_custom_voice`, and the 1.7B CustomVoice checkpoint. FlashAttention 2 is an optimization, not a hard runtime dependency: it is selected only when the extension imports and the selected CUDA device reports an Ampere/Ada/Hopper capability (8.x/9.x). Missing extensions, unavailable CUDA, unsupported devices, and capability-probe failures use the default Transformers/PyTorch attention backend instead of failing model initialization.

Faster-Whisper supports CPU INT8 and GPU execution. This service defaults to CPU INT8 `small` to keep the ASR path viable on a modest host. The model must be downloaded in advance for offline use.

## Install

Use Python 3.12 in a dedicated virtual environment. Install CUDA/PyTorch builds matched to the actual GPU before installing `qwen-tts`; do not install arbitrary CUDA wheels on ARM64.

```bash
python3 -m venv .venv
. .venv/bin/activate
pip install --upgrade pip
pip install -r requirements.txt
cp .env.example .env
# Edit .env and set a random token.
set -a; . ./.env; set +a
uvicorn app.main:app --host 127.0.0.1 --port 8765
```

Expose only through a TLS reverse proxy with a valid certificate. Keep the app bound to loopback; do not expose port 8765 directly to the internet. Android must use HTTPS and the same bearer token stored using Android Keystore.

## Offline preparation

Before disconnecting the host, download the Faster-Whisper model into `MODEL_CACHE`, set `WHISPER_MODEL_PATH` to its local directory, and download Qwen3-TTS tokenizer and selected checkpoint to local storage supported by `from_pretrained`. Verify both models load, then disable outbound access and run real inference tests. Model downloads and first-load tests are not performed by this source package.

## Tests

```bash
pip install pytest httpx
pytest -q
```

Unit tests mock inference; they do not prove model weights, CUDA, or audio quality.

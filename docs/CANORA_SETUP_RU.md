# Canora Russian setup for AutoMindAI

Canora is a local Russian text-to-speech model with one designed voice, vera. AutoMindAI runs its ONNX model through ONNX Runtime; the model's supplied g2p_ru.py converts Russian text into phonemes.

## Requirements

- Windows 10/11 x64.
- Python 3.10–3.12 x64.
- Canora Russian model files downloaded into a dedicated folder.
- ONNX Runtime CPU and RUAccent resources for Russian stress placement.

## Installation

Run PowerShell from the AutoMindAI repository root:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\tools\setup_canora_voice.ps1 -ModelDirectory "D:\AutoMindAI\models\canora-russian"
```

The script explicitly installs dependencies and downloads the model. On first G2P initialization, RUAccent may download approximately 690 MB of language resources. Keep PowerShell open until setup completes.

After setup, synthesis is configured for offline operation: the C++ adapter sets HF_HUB_OFFLINE=1 for its worker process. The model and RUAccent resources must already be present locally.

## Required model files

The selected model directory must contain:

- config.json
- g2p_ru.py
- onnx/model_quantized.onnx (or another compatible ONNX file)
- voices/vera.bin

The vera.bin file must contain 510 × 256 float32 values. Select the ONNX file using voice.onnx_model.

## Configuration keys

- voice.enabled = true
- voice.engine = canora
- voice.python = python
- voice.worker = tools/canora_worker.py
- voice.model_dir = D:/AutoMindAI/models/canora-russian
- voice.onnx_model = D:/AutoMindAI/models/canora-russian/onnx/model_quantized.onnx
- voice.voice_id = vera
- voice.speed = 1.0

Paths should be absolute in the application configuration. The configured Python executable may be a full path or a command resolved through PATH.

## Limitations

Canora Russian has only the vera voice. The model card documents no emotion or emphasis controls; VoiceStyle therefore does not alter its prosody yet. Long responses are divided into sentences and shorter phoneme chunks, with a short pause between chunks.

The adapter returns normalized PCM audio. It must be called away from the GUI thread because the external worker is synchronous and has a bounded timeout. GUI playback and chat integration are a separate step.

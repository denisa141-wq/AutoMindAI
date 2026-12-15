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

## Optional Russian phoneme alignment

AutoMindAI can use Montreal Forced Aligner (MFA) to locate Russian phones in the generated Canora WAV. This is a separate, local CPU process; the TTS model itself does not provide phone durations. If MFA is not installed or an utterance cannot be aligned, synthesis still succeeds and the avatar uses the existing approximate text-timed fallback.

Install Miniforge/Conda first, then run from the repository root:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
.\tools\setup_russian_aligner.ps1
```

The setup creates an isolated `automindai-aligner` environment, installs MFA 3.3.8, downloads the Russian acoustic model and pronunciation dictionary, and stores the executable/model settings in the current Windows user's environment. Restart AutoMindAI after installation. The setup downloads several model packages and therefore requires an internet connection and additional disk space.

The Russian MFA acoustic model and dictionary use the MFA IPA phone set. The phone-to-viseme adapter maps supported Russian phones into the existing avatar viseme groups. MFA provides interval boundaries, not calibrated per-phone confidence probabilities; AutoMindAI uses a neutral viseme weight for these aligned intervals.

MFA is a forced aligner: it assumes the supplied transcript matches the generated audio. It can produce poor boundaries for unusual names, numbers, foreign words, or pronunciations absent from the dictionary. A missing or invalid alignment is rejected and falls back safely; it is not silently treated as exact.

## Real voice-pipeline smoke test

After installing Canora and Russian MFA, open a **new** PowerShell window from the repository root and run:

```powershell
python .\\tools\\validate_voice_pipeline.py
```

The script synthesizes a short Russian phrase with the installed Canora model, invokes the configured local MFA executable, and checks that a valid mono 24 kHz PCM16 WAV and 1–512 ordered IPA phone intervals are produced. It downloads nothing. A failure reports whether the problem is a missing model, missing MFA configuration, synthesis failure, or missing/invalid alignment. A successful result validates the local Canora-to-MFA path only; it does not prove that the Qt playback clock or the Unreal/MetaHuman face rig is synchronized. Keep the test phrase under 30 seconds because the current viseme protocol has a 30-second per-turn timing bound.

## Limitations

Canora Russian has only the vera voice. The model card documents no emotion or emphasis controls; VoiceStyle therefore does not alter its prosody yet. Long responses are divided into sentences and shorter phoneme chunks, with a short pause between chunks.

The adapter returns normalized PCM audio. It must be called away from the GUI thread because the external worker is synchronous and has a bounded timeout. GUI playback and chat integration are a separate step.

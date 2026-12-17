# NVIDIA ACE and ready-made UE 5.6 components — evaluation

Date: 2026-12-17
Status: source review only; no external plugin or model has been copied into production.

## Highest-priority candidate: NVIDIA ACE for Games

Official entry: https://developer.nvidia.com/ace-for-games
Official Audio2Face collection: https://github.com/NVIDIA/Audio2Face-3D
Official ACE Game Agent SDK samples: https://github.com/NVIDIA/ACE

NVIDIA currently publishes UE 5.6 downloads for ASR, local SLM, TTS and Audio2Face-3D workflows. The UE plugin suite is described as local/RTX-optimized and MIT-licensed; individual model weights and sample assets have separate terms and must be audited separately.

### Components worth testing

- **ACE ASR:** Unreal plugin with C++/Blueprint integration. The current ACE stack includes Riva Parakeet TDT 600M multilingual ASR; NVIDIA reports 25 supported languages. Validate that the exact downloadable UE 5.6 package includes the desired Russian model and determine runtime GPU requirements before adopting.
- **ACE SLM:** local GGUF inference and function calling; NVIDIA documents Qwen 3.5 4B and multilingual support. Compare with AutoMindAI's existing provider-neutral local Qwen/ONNX and hybrid provider before importing any runtime.
- **ACE TTS:** Chatterbox Turbo 350M, with multilingual Chatterbox 500M model support reported for 24 languages. Validate Russian voice quality, latency, voice/model terms, memory use and whether output can be returned as PCM to the existing Qt host.
- **Audio2Face-3D UE 5.6 plugin:** source plugin listed as MIT and explicitly targets UE 5.5/5.6. It generates facial performance from audio and has MetaHuman examples. Model weights use NVIDIA Open Model License or other model-specific terms. Use initially as an isolated evaluation tool only; do not let it write to the production face rig concurrently with the existing MHR face pipeline.

### Integration decision

Do not move the full ACE pipeline into Unreal. AutoMindAI already owns microphone capture, Faster-Whisper STT, Canora/Piper/Qwen3 TTS adapters, turn control, Qt playback and an authenticated Qt-to-UE WebSocket. Keep those responsibilities in the host.

Preferred experiments:
1. Benchmark NVIDIA Parakeet against existing Faster-Whisper using the same recorded Russian and English corpus, with WER/CER, real-time factor, first-result latency, peak VRAM/RAM and CPU/GPU utilization.
2. Benchmark Chatterbox against Canora/Piper/Qwen3 for Russian pronunciation, naturalness, synthesis latency, memory and voice licensing.
3. Run Audio2Face-3D only on a disposable copy of the MHR face asset or a separate calibration scene. Export animation curves/weights, then test an explicit mapping to AutoMindAI's 72 expression coefficients. Never bind its writer directly to the production face component until a single-writer arbitration and regression test exists.
4. Keep each NVIDIA component optional behind a provider interface. The application must retain CPU/local fallback when NVIDIA GPU/runtime is absent.

## Other ready-made UE 5.6 candidate

**Runtime Speech Recognizer** (Georgy Dev): https://dev.epicgames.com/community/learning/tutorials/b6Xa/fab-offline-realtime-speech-recognition-in-unreal-engine

- UE 5.6+ workflow, offline Whisper-based recognition, streaming and file recognition, VAD and 95+ languages including Russian.
- Fab plugin dependency and commercial terms/pricing must be checked before adoption.
- Functionally overlaps the existing Faster-Whisper worker. It is not a default integration candidate; only compare if the packaged plugin provides materially lower latency or easier mobile deployment than the current worker.

## Other architecture references

- **UnrealVoiceAgent2:** https://github.com/pikeswe/UnrealVoiceAgent2 — UE 5.6 local voice companion with Qwen3, streaming Kani-TTS and WebSocket bridge. Linux/WSL2 only; not a native Windows build candidate. Inspect protocol and streaming design only.
- **LocalMultimodalLLM:** https://github.com/isundahl/LLM_Plugin — Apache-2.0 plugin, but current Starter targets UE 5.8/5.9. Do not copy binaries into UE 5.6. Reuse only portable ideas/interfaces after a source-level compatibility audit.
- **CI-MetaHuman:** https://github.com/companionintelligence/CI-MetaHuman — useful architecture reference, but UE 5.8 and PolyForm Noncommercial license; no code transfer into a commercial-capable branch without separate permission.

## Non-negotiable AutoMindAI invariants

- Preserve Meta MHR v1.0.1 LOD0, exactly 126 canonical bones, hierarchy, bind pose, morph targets and Skin Weights.
- Keep existing Qt/C++ control plane and authenticated loopback WebSocket.
- Keep one active face-curve writer; no competing facial animation components.
- Keep cloud transfer opt-in; local inference remains possible without internet.
- Pin upstream versions, preserve all notices, record model hashes/licenses, and gate adoption on UE 5.6 compile plus reproducible tests.

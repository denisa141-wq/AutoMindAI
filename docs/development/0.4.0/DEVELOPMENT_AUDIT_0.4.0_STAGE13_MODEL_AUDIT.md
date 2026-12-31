# AutoMindAI Android 0.4.0 — Stage 13: Model Provisioning and Runtime Policy Audit

Date: 2026-12-29

## Scope

Audited the Qwen3 0.6B Q8_0 model provisioning constants and the Kotlin path from model admission policy to the process-local embedded llama.cpp runtime. No production source changes were necessary in this stage; the checks did not establish a reproducible defect that justified modifying runtime behavior.

## Verified

- The pinned Hugging Face model revision used by `QwenModelDownload` is `23749fefcc72300e3a2ad315e1317431b06b590a`.
- The upstream file record reports `639,446,688` bytes and SHA-256 `9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031`; these match `EXPECTED_BYTES` and `EXPECTED_SHA256` in the Android downloader.
- Kotlin runtime policy smoke harness compiled and executed against the production policy/manager/prompt classes: GGUF magic preflight, memory/profile admission, cloud-preferred rejection, prompt special-token escaping, manager reuse and cloud failover all PASS.
- Server gateway tests: Speech 6/6 PASS; Memory 9/9 PASS; total 15/15.
- Linux x86_64 `automindai_native` target rebuilt successfully; all four JNI entry points remain exported.

## Limits

- Kotlin smoke harness is a host-side subset test with a small synthetic GGUF header, not an Android Gradle/JUnit build.
- The official 639 MB model was not downloaded into this workspace, so real model loading and inference remain unverified.
- Android SDK/NDK and a connected Android device are unavailable in this environment. No APK, ARM64 Android library, or device test is claimed.
- No production code was changed in this stage. Existing runtime, model download and manager behavior remain intact.

## External source

Hugging Face model file record at the pinned revision:
https://huggingface.co/Qwen/Qwen3-0.6B-GGUF/blob/23749fefcc72300e3a2ad315e1317431b06b590a/Qwen3-0.6B-Q8_0.gguf

## Decision

Keep the current pinned model metadata. Continue with Android toolchain/device validation when the SDK/NDK and device build environment are available. Do not mark local Android inference complete based on host-only checks.

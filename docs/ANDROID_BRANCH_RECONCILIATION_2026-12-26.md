# Android branch reconciliation — 2026-12-26

Repository: denisa141-wq/AutoMindAI
Default branch: main
Main HEAD observed: 75e1de8e19566825b2ad365a0df36cbcbfcc485f
Audit scope: all 224 repository branches inventoried; 16 Android/mobile-named branches compared against main.

## Result
No Android/mobile branch was found to contain an Android source module/file path that is absent from current main. The old branch snapshots are either already represented in main, fully behind main, or diverged with older versions of files that have since evolved. No branch or PR was merged because there is no verified missing Android implementation to merge; merging old diverged snapshots would risk reverting newer code or introducing conflicts.

Open PRs at the time of check: none (GET /pulls?state=open returned an empty list).

## Android branch comparison

| Branch | Ahead / behind main | Reconciliation |
|---|---:|---|
| android/runtime-telemetry-monitor-2026-12-22 | 31 / 332 | Diverged; runtime monitor and thermal sensor paths exist in main; older file revisions must not replace main. Related closed PR #436 was superseded by later runtime work; PR #511 merged. |
| architecture/full-windows-android-feature-parity | 2 / 417 | Diverged; parity document exists in main; do not merge old snapshot. |
| codex/android-avatar-document-import | 0 / 1439 | Fully behind; no unique commits. Branch also contains old release archives/workflow material absent from main; not an Android code gap. |
| feat/android-embedded-llama-cpp-runtime | 25 / 458 | Diverged; JNI/runtime/model-policy files exist in main; PR #354 closed unmerged and the current mainline Android llama runtime was integrated through later work including PR #356. |
| feature/android-apk-chat-mvp | 38 / 464 | Diverged; Android app, chat socket, smoke test and docs exist in main. Branch has unrelated historical UE validation/workflow files not present in main; not a reason to merge the stale branch. PR #342 closed unmerged; later Android chat/CI work was merged. |
| feature/android-hardware-telemetry-contract-2026-12 | 0 / 1130 | Fully behind; no unique commits. Older branch tree carries historical archives/workflows absent from main. |
| feature/android-runtime-profile-adapter-2026-12 | 0 / 1131 | Fully behind; no unique commits. Current runtime adapter is already in main. |
| fix/android-emulator-adb-recovery | 10 / 416 | Diverged; instrumentation scripts/workflow and Android test paths exist in main. |
| fix/android-emulator-x86_64-abi | 1 / 417 | Diverged; x86_64 build configuration exists in main. PR #375 closed unmerged; current CI/build configuration supersedes this snapshot. |
| fix/android-instrumentation-diagnostics-timeouts | 3 / 417 | Diverged; diagnostics workflow and instrumentation tests exist in main. PR #376 closed unmerged; later CI fixes were merged. |
| fix/android-instrumentation-result-gate | 6 / 443 | Diverged; instrumentation result gate paths exist in main. PR #363 closed unmerged; later instrumentation/CI work was merged. |
| fix/android-local-model-bounded-queue-2026-12-22 | 30 / 330 | Diverged; EmbeddedLocalModelManager and runtime queue paths exist in main. PR #442 closed unmerged; later runtime integration/fixes including #511 are in main. |
| fix/android-maven-central-mirror-2026-12-21 | 9 / 339 | Diverged; Gradle settings/workflow/docs paths exist in main. PR #427 closed unmerged; later mainline build updates supersede it. |
| fix/android-nonblocking-startup | 0 / 418 | Fully behind; no unique commits. |
| ui/android-shared-theme-foundation | 10 / 417 | Diverged; Android theme resources and parity files exist in main. PR #369 closed unmerged; shared UI follow-up was merged through later UI work. |
| ui/android-workstation-dashboard | 3 / 417 | Diverged; Android dashboard changes are represented in current MainActivity. PR #370 closed unmerged; later unified dashboard/theme work was merged. |

## Related PR status
Merged Android/mainline work confirmed in repository search:
- #511 Android runtime applied-profile propagation and CI coverage.
- #508 Android PCM gateway fixture correction.
- #505 authenticated Faster-Whisper gateway core.
- #504 bounded Android PCM audio ingress primitives.
- #482 audio/TTS/ECU/Qwen3-TTS hardening.
- #481 GGUF validation.
- #480 audio session protocol v1.
- #479 Qwen ChatML prompt hardening.
- #478 local model provisioning lifecycle.
- #476 local Qwen GGUF provisioning.
- #475 local-first AI connection.
- #473 reproducible Android APK CI.
- #469 speech presentation event codec.
- #465 bounded GGUF runtime and thermal telemetry.
- #445 component temperature/workload throttling.
- #444 runtime monitor event coalescing.
- #443 local model lifecycle cleanup.
- #441 guarded embedded GGUF CPU fallback.
- #440 JNI UTF-8/native failure hardening.
- #439 bounded llama.cpp generation.
- #438 runtime memory-profile admission.
- #437 runtime profile applied to workloads.
- #433 emulator APK verification timeout fix.
- #429 SDK 37/Maven mirror rebase.
- #389 emulator failure diagnostics.
- #384 workstation dashboard/theme/conversational mood.
- #382 instrumentation report verification.
- #381 startup stability and instrumentation result gate.
- #378 Windows/Android parity contract.
- #361 Android WebSocket chat and Russian voice hybrid backends.
- #356 Android llama.cpp runtime on current mainline.
- #352 Android cloud-first chat with local fallback.
- #351 Android runtime policy parity.
- #349 APK publication from CI.

Closed, unmerged PRs inspected as stale/superseded candidates include #442, #436, #342, #354, #376, #375, #363, #373, #371, #370, #369, #427 and #397. These are not reopened or merged because their Android source changes are already represented by newer mainline files or later merged PRs.

## Safety and merge decision
- No force-push, branch deletion, PR reopening, or merge was performed.
- No changes were made to Android source, avatar skeleton, anatomy or Skin Weights.
- Branch comparisons report substantial behind counts (330–1439 commits) and divergent histories for most old feature branches. Direct branch merges are unsafe.
- Tree inventory confirms Android source paths from these branches are present in main. File contents have evolved; do not replace current main files with old branch snapshots.
- The legacy release archives and unrelated UE validation files found on some historical branches were deliberately not imported.
- GitHub CI was not re-run by this audit. This was a repository metadata/tree comparison, not a local build/test run.

## Next action
Continue from main HEAD 75e1de8e19566825b2ad365a0df36cbcbfcc485f. Any additional unmerged branch must be handled as a targeted patch: inspect its commit intent and exact diff, transplant only a demonstrably missing change, then run the full relevant CI before merge.

# AutoMindAI 0.26.1 — repository audit

Audit date: 2026-12-07
Audited ref: codex/automindai-fix (PR #3)
Scope: repository tree, root build configuration, CI workflows, product documentation, GUI entry point, AI conversation interface, OBD-II/ELM327 foundation.

## Executive summary

The current branch passes its configured CI checks, but this does not mean the complete AutoMindAI product is implemented. The repository currently contains a small working C++ foundation plus versioned archives and patch bundles that CI overlays during the integration build. The integrated build is therefore not yet the same thing as a clean, directly buildable source tree.

## Confirmed strengths

- C++20 / CMake foundation and portable CLI build.
- Qt Quick desktop target is optional and is compiled in the Qt CI workflow.
- Assistant profile settings are validated and persisted.
- OBD-II two-byte DTC decoding and a limited set of standard Mode 01 PIDs exist.
- ELM327 text parsing, serial-port transport and command client exist.
- The ELM327 client uses bounded timeouts/retries and rejects further commands after transport desynchronization.
- Plugin loading validates ABI metadata and keeps the library loaded while its plugin instance exists.
- Integration CI for the patch-assembled project passed 26/26 tests; Qt CI passed on Linux and Windows for the audited commit.

## Findings and risks

### P0 — Multiple competing source-of-truth locations

The repository root is based on the 0.11.0 project. The integration workflow extracts a base ZIP, overlays 0.12.0–0.26.1 patch ZIPs, applies additional source/CMake transformations, and only then builds the integrated project. The root CMake build and the patch-integrated build are consequently different source configurations.

Impact:
- A developer opening the repository and building the root does not build the same integrated feature set tested by the integration workflow.
- Changes can exist only inside patch archives and not as normal reviewable source files.
- CI-only source transformations can hide integration drift.
- Release reproducibility depends on the exact contents and ordering of nested ZIP files.

Required correction:
- Establish one canonical source tree in the repository.
- Bring all reviewed 0.12.0–0.26.1 module sources, headers, tests and docs into that tree.
- Remove build-time source rewriting and nested patch overlay from the normal build.
- Keep historical archives only as immutable backups/releases, not as active build inputs.
- Build the same CMake project in Linux and Windows CI.

### P1 — Automotive capability is still a limited OBD-II foundation

Confirmed implemented scope is standard OBD-II decoding, a subset of PIDs, ELM327 text parsing and serial-port communication. Documentation explicitly says that ISO-TP multi-frame reassembly, K-line, J2534, raw CAN hardware support, manufacturer-specific diagnostic sessions and DTC descriptions are not implemented.

No ECU Flash/EEPROM read/write, ECU programming, actuator tests or immobilizer operations are implemented. These must not be presented as working features in the UI.

Required correction:
- Separate implemented features from planned features in the interface.
- Build a transport abstraction and verified protocol layers before manufacturer-specific diagnostics.
- Add vehicle/ECU identification and capability discovery before exposing supported service actions.
- Require explicit authorization, backups, validation and confirmation for any future write operation.

### P1 — AI conversation layer has no concrete model provider

The root source includes an IModelProvider interface and ConversationEngine, but no concrete cloud/local provider implementation is wired into the application or GUI. The AI core documentation also states that persistent memory, retrieval, tool execution, multi-agent review, speech and avatar are separate/not yet included.

Required correction:
- Add a provider registry and at least one explicitly configured provider adapter.
- Keep API keys outside source control and use bounded network timeouts.
- Expose provider status/errors to the UI without pretending a model is connected when it is not.

### P1 — Voice and avatar are preference fields/placeholders only

Assistant profile settings persist name, language, avatar style/gender and voice preferences. The UI documentation states that avatar previews are vector placeholders and no speech engine is bundled. No TTS/STT, real 3D assets or lip synchronization are wired.

Required correction:
- Treat voice/avatar as capability-gated modules.
- Show a clear unavailable/not configured state until actual engines/assets are installed.
- Keep user-selected preferences persisted independently from runtime availability.

### P2 — UI status wording overstates readiness

The QML dashboard contains an always-visible “ЯДРО ГОТОВО” status indicator, while the actual application core does not establish a model provider or vehicle connection. The navigation also includes automotive pages that are placeholders.

Required correction:
- Replace the unconditional ready indicator with separate runtime states: application, AI provider, adapter/vehicle connection, knowledge base and voice.
- Mark incomplete pages as planned or unavailable until connected to real services.

### P2 — Native plugins are not sandboxed

The plugin ABI loads native shared libraries in-process with the host's operating-system permissions. The documentation correctly warns that ABI validation is not a security sandbox.

Required correction:
- Keep autoload disabled by default.
- For untrusted extensions, use a separate worker process, narrow IPC contract and capability allowlist rather than loading native code in-process.

### P2 — Historical metadata is stale/inconsistent

Root FILE_MANIFEST.txt and TEST_REPORT.txt describe 0.10.0, while README describes 0.11.0 and the integration workflow assembles 0.26.1. The repository also contains multiple historical release trees and archives.

Required correction:
- Generate the manifest and test report from the actual canonical build.
- Keep version numbers and documentation synchronized.
- Clearly label historical releases and avoid using them as the active source tree.

## CI interpretation

For commit 456c02deb8405f813c3bb5d45af80d7048c3bed0:
- Patch-integrated Release build: successful.
- CTest: 26/26 passed.
- Qt CI: Linux and Windows builds/tests passed.

These results validate the CI configurations that ran. They do not prove physical vehicle compatibility, ECU programming safety, complete AI connectivity, voice/avatar functionality or the full feature roadmap.

## Recommended implementation order

1. Consolidate the 0.26.1 integrated source into one canonical repository tree and remove CI-only source patching.
2. Make capability/status reporting truthful in the UI; distinguish implemented, unavailable and planned features.
3. Complete the AI provider connection and configuration/security boundary.
4. Add automotive transport/protocol layers incrementally, with hardware-in-the-loop tests before claiming vehicle support.
5. Add knowledge ingestion, retrieval and controlled learning as independently tested services.
6. Add voice/avatar runtime modules only after provider, lifecycle and capability interfaces are stable.
7. Expand automated tests and add sanitizer/static-analysis jobs.

## Audit conclusion

The project has a valid compilable foundation and a passing integrated test set, but it is not yet a complete diagnostic/ECU engineering application. The highest-risk engineering issue is the split source of truth between the root tree and the ZIP-based integration pipeline. Resolve that before adding more features.


## Follow-up hardening — 2026-12-07

Changes prepared on PR #4:

- The repository root is now the build source used by the canonical Linux Debug workflow; the previous ZIP extraction, ordered patch overlay, and CI-only compatibility rewrite have been removed from that workflow.
- CMake now builds `automind_qt_transport` as a separate optional target when Qt Network is installed. This keeps the portable core independent of Qt while ensuring the HTTPS transport source is compiled in Qt-enabled CI.
- The GUI no longer displays an unconditional green “core ready” state. It reports only that the interface has started; provider and vehicle connection states remain unclaimed until runtime wiring exists.
- README and source manifest have been updated to describe the actual 0.26.1 tree.

Additional defect found and corrected:
- Qt Network reports HTTP 4xx/5xx through `QNetworkReply::error()` while still providing a valid HTTP status and response body. The transport previously discarded this response as a generic network failure. It now preserves HTTP responses when a status code exists, allowing the provider to report structured API errors. A missing HTTP status remains a transport/TLS failure.

Still outstanding:
- The Qt HTTPS adapter is a library target, not yet connected to a user-facing chat screen or provider configuration flow.
- AI memory/retrieval components are not yet exposed through the GUI.
- Vehicle support remains limited to the documented OBD-II/ELM327 path; OEM protocols and ECU programming are not implemented.
- The source manifest is informational; release snapshots under `releases/` remain historical copies and should be rationalized separately.

Validation status for this follow-up must be taken from PR #4 checks, not inferred from the previous PR #3 results.

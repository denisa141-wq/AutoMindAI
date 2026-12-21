# AutoMindAI Development and Quality Rules

These rules apply to every change in AutoMindAI, including core C++, AI/LLM components, Unreal Engine integration, avatar systems, Blender assets, build tooling, documentation, and CI.

## 1. Required order of work

1. Inspect the affected code, its callers, dependencies, interfaces, tests, and relevant architecture documentation.
2. Identify the root cause of each failure or recurring error pattern. Do not treat repeated symptoms as unrelated defects without evidence.
3. Make the smallest coherent fix at the correct layer. Avoid suppressing diagnostics, weakening tests, or adding workarounds that conceal the cause.
4. Run the available formatter, static analysis, lint, build, unit, integration, and regression checks relevant to the change.
5. Re-run checks after the final edit. Review the diff for unintended changes, generated files, secrets, and unrelated modifications.
6. Only then push the change and open or update a Pull Request.
7. Treat GitHub Actions and other remote CI as an independent verification gate. A local pass does not replace CI, and a CI pass does not excuse missing relevant local checks.

## 2. Pre-push quality gate

Before pushing, record the commands run and their outcomes. At minimum:

- Confirm the working tree and target branch; do not make unrequested changes to `main`.
- Check formatting and static diagnostics for changed code.
- Build the affected targets using the repository's documented toolchain.
- Run the relevant unit and integration tests.
- Run regression tests for previously fixed defects and recurring failure patterns.
- Check dependency/API compatibility across affected modules.
- Review the final diff and ensure no test was skipped, disabled, or weakened merely to obtain a pass.

If a required check cannot be run because the source, toolchain, hardware, credentials, or platform is unavailable, state that limitation explicitly in the PR. Never report an unrun check as passed.

## 3. Root-cause and recurring-error control

For each recurring or cross-module failure:

- Group related failures by common cause (shared API, dependency, generated contract, build configuration, data format, or architectural assumption).
- Fix the common cause where it belongs instead of repeatedly patching downstream symptoms.
- Add or update a regression test that fails before the fix and passes after it.
- Document the pattern and the prevention rule when it is likely to recur.
- Check adjacent modules for the same faulty assumption before declaring the issue resolved.

## 4. Safe automated fixes

Automated fixes may be applied only when their behavior is deterministic, scoped, and reviewable (for example formatting, include ordering, or mechanically safe code transformations).

Do not automatically make high-impact semantic changes, delete or replace assets, rewrite interfaces, alter persistent data formats, or change safety-sensitive behavior without explicit review and appropriate tests.

## 5. Avatar, anatomy, skeleton, and skin weights

Changes affecting the avatar pipeline require additional safeguards:

- Preserve the approved anatomical structure and existing compatible systems.
- Treat the MHR 126-bone skeleton as the required target where the MHR integration is concerned; do not silently substitute the legacy 66-bone rig.
- Do not infer compatibility from bone count alone. Validate bone names, hierarchy, transforms/orientation, scale, mesh binding, and deformation behavior.
- Do not automatically merge rigs or transfer Skin Weights when compatibility has not been demonstrated.
- Require explicit inspection and validation (including deformation checks) before accepting changes to skeletons, anatomy, muscles/tendons, or weights.
- Keep a known-good source asset or reproducible baseline and report exactly what was compared.

## 6. Pull Request and merge policy

- PR descriptions must summarize the root cause, the fix, affected modules, tests run, and any checks not run with reasons.
- Do not claim that a change is verified unless evidence exists in the current run or CI result.
- Do not merge while required checks are pending or failing, or while blocking review findings remain unresolved.
- Keep changes focused. Avoid mixing unrelated refactors, asset changes, and feature work in one PR.
- Never force-push or rewrite shared history unless explicitly authorized and coordinated.

## 7. Completion criteria

A task is complete only when the intended behavior is implemented, relevant checks have passed, regression risk has been assessed, and the final state is accurately reported. If verification is incomplete, mark the work as incomplete and list the remaining checks.

**Core rule: find and fix the cause, verify the whole affected change, then send it to GitHub.**

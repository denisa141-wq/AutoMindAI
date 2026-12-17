# Ara 3D Gen — staging evaluation for AutoMindAI

Date: 2026-12-17
Status: upstream source and README inspected; candidate approved for isolated staging evaluation only. Not integrated into the production avatar runtime.

## Candidate

Upstream: https://github.com/olatunde85/3d-gen
Observed mirror/renamed repository: https://github.com/Jijjy/humanoid-maker

The inspected README describes Ara 3D Gen as a self-hosted, offline-capable human character generator with browser UI and headless CLI. It exports GLB, FBX, OBJ and ZIP bundles and documents Unreal FBX import. The project reports MakeHuman CC0 character data, MIT source code, 900+ morph targets, 219 detail sliders, multiple body detail levels, facial expressions, teeth/tongue, talking/lip-sync shapes, and 117 animation clips in the inspected README revision. Its own tests report automated export and GLTF validation; these are upstream claims and have not yet been independently run by AutoMindAI.

The inspected README documents three skeleton options:
- game rig: 65 bones, Mixamo names;
- lite rig: 25 bones;
- full MakeHuman rig: 163 bones including face.

This is not compatible with the canonical Meta MHR-126 skeleton by bone count or demonstrated hierarchy. Do not transfer weights, replace the canonical MHR rig, or map face channels by guessed names.

## Licensing review

- Repository code: MIT (retain copyright and license notice).
- MakeHuman character data: CC0 1.0, downloaded separately by the upstream setup script; preserve its asset-license notice.
- Motion clips: the inspected README attributes captured clips to the CMU Graphics Lab Motion Capture Database and states commercial use is allowed but resale of raw data is not. Preserve source attribution and independently verify the exact clip inventory and terms before redistribution.
- Other third-party assets/plugins must be reviewed separately; the repository MIT license does not automatically cover them.

## AutoMindAI decision

Use Ara 3D Gen only as a candidate generator for disposable NPCs, preview characters, and import/retargeting test fixtures. It may reduce manual character authoring time. It is not the selected replacement for the main digital human.

Safe evaluation sequence:
1. Pin an exact upstream commit and archive its LICENSE, asset notices, package lock, and dependency inventory.
2. Run the upstream setup/build/tests in an isolated workspace; record actual results rather than relying on README claims.
3. Generate one neutral adult test character and export FBX and GLB with the full MakeHuman rig and facial features enabled.
4. Import into a disposable Unreal test project; inspect scale, axis, materials, skeleton, bind pose, skin deformation, morph targets, teeth/tongue, and animation clips.
5. Test retargeting to the AutoMindAI animation layer without altering the canonical MHR-126 assets.
6. If testing face data, map only explicitly verified channels. Keep the existing MHR face writer as the sole production writer.
7. Record import warnings, performance, file sizes, dependency licenses, and visual review before deciding whether to keep the tool.

## UE 5.6 verification status

The UE 5.6 native editor build and visual import test were not run in this CI cycle. For the PR #292 merge decision, the user explicitly waived this manual UE 5.6 gate. This is recorded as **WAIVED / NOT RUN**, not passed. Production runtime acceptance and activation of external providers remain unverified until a real UE 5.6 build and visual test are completed.

## Protected invariants

- Keep Meta MHR v1.0.1 canonical 126-bone rig, hierarchy, bind pose, geometry, morph target names, and skin weights unchanged.
- Keep existing AvatarFaceAnimationComponent, FaceCurveDriverComponent, and MhrExpressionRuntimeComponent ownership intact.
- No second microphone/session manager, face-curve writer, or conversation coordinator.
- All non-MHR character assets remain in a separate staging area until review and explicit compatibility proof.

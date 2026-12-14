# AutoMindAI avatar rigging guide

## Canonical skeleton

The only permitted full-body skeleton is the official Meta MHR v1.0.1 LOD0 rig with exactly 126 joints.

- Preserve all native joint names, hierarchy, bind pose and source skin weights.
- Use `assets/mhr_126_bone_catalog_ru.json` for English UI labels and Russian descriptions.
- Display labels are metadata only; they must never rename glTF nodes or runtime bones.
- Validate the exported GLB against the 126-joint catalog and inspect all seven source LODs.

## Facial animation

The MHR expression runtime adapter is the integration path for facial controls. The expression map and the actual imported mesh must agree on every channel before the channel is enabled.

Required validation includes independent blink, brow, gaze, jaw, lip and tongue motion. A declared expression channel is not proof that the target mesh contains a working morph or joint binding.

## Muscle and connective tissue

`assets/mhr_126_muscle_bindings.json` currently contains 26 coarse muscle-to-segment mappings. It does not contain calibrated anatomical origins, insertions, entheses or production attachment coordinates.

No production muscle, tendon or ligament deformation is currently claimed. Calibrate landmarks directly on the MHR surface and validate weights on disposable duplicates before runtime use.

## Qt and Unreal runtime

The former Qt/Balsam procedural avatar generator has been retired because it produced a different skeleton. The Qt companion uses its built-in presentation until a Qt-native MHR-126 asset pipeline is implemented.

UE5.6 is the native MHR runtime target. Import, animation, IK, Physics Asset, facial controls, skin deformation and LOD behavior must be validated in UE5.6 on supported hardware before production release.

## Validation limits

A successful Blender export or CI contract test does not prove photorealistic appearance, correct skin deformation, facial quality, runtime performance or UE5.6 compatibility. Report each validation gate separately.

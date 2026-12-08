# AutoMindAI avatar rigging guide

This guide is the production asset contract for the first animated assistant character. The reference portrait is a visual target only; it is not itself a rigged model.

## Required facial morph targets

Create these glTF morph targets on the face mesh. Names are case-sensitive and must be exported in `mesh.extras.targetNames`.

| Morph target | Purpose |
| --- | --- |
| `eyeBlinkLeft`, `eyeBlinkRight` | Independent eyelid closure |
| `browDownLeft`, `browDownRight` | Frown / concern |
| `browInnerUpLeft`, `browInnerUpRight` | Sad expression |
| `mouthSmileLeft`, `mouthSmileRight` | Smile / happiness |
| `mouthFrownLeft`, `mouthFrownRight` | Sad mouth |
| `jawOpen` | Open mouth / future speech |
| `mouthPucker` | Lip pursing / future visemes |

The first runtime adapter will combine these weights rather than relying on one baked expression per emotion. Keep neutral at weight 0 and clamp each target to 0..1.

## Required skin joints

These exact joint names must exist in the glTF node list and be referenced by at least one `skin.joints` array:

- `Neck` and `Head` for head pose.
- `Eye.L` and `Eye.R` for eye direction.
- `Hair.Front.01` and `Hair.Front.02` for front locks.
- `Hair.Side.L.01` and `Hair.Side.R.01` for side locks.

Hair meshes must have valid skin weights for the hair joints. Use additional child joints for longer strands if needed; the adapter can later support more than one segment per lock.

## Blender export checklist

1. Keep the character mesh, armature, face shape keys and hair weights in one Blender scene.
2. Apply object scale and rotation before binding the mesh to the armature.
3. Ensure every required joint has a unique exact name and is included in the exported skin.
4. Create all required face shape keys on the face mesh. Avoid duplicate names.
5. Give hair locks enough geometry segments to bend; weight them to the named hair joints with smooth transitions.
6. Export glTF 2.0 as binary `.glb`, with skinning and shape keys enabled.
7. Keep texture images embedded or use valid relative paths. Do not rely on temporary absolute paths.
8. Run `python tools/validate_avatar_glb.py path/to/assistant.glb`.
9. Open the exported GLB in a viewer and visually test blinking, every expression, head movement and hair deformation.

## Validation limits

The validator checks file structure, morph target names/counts and skin joint membership. It does not evaluate mesh topology, vertex weights, facial quality, bone orientation, animation range, texture appearance or frame rate. A successful validation is necessary but not sufficient for accepting the asset.

## Runtime integration status

The app currently targets Qt 6.8.3. Qt Quick 3D's documented `RuntimeLoader.queryAll()` API is introduced in Qt 6.12, so the existing 6.8 runtime loader cannot yet be used with that newer query-based discovery path. The next adapter must either use a compatible pre-converted/static scene representation or deliberately raise the Qt baseline after testing Windows and Android. Do not silently depend on a 6.12-only API while claiming 6.8 support.


## Qt 6.8 runtime asset path

Qt Quick 3D 6.8 supports morph targets through `Model.morphTargets` and `MorphTarget.weight`. The current application uses `RuntimeLoader`, which loads GLB/GLTF into a Node but does not expose a documented API for enumerating child mesh Models and attaching morph targets dynamically.

For the first rigged assistant asset, use a controlled offline import pipeline:
1. Validate the source GLB with `tools/validate_avatar_glb.py`.
2. Import it with the Qt 6.8 Balsam tool into the Qt Quick 3D runtime asset format.
3. Inspect the generated scene and identify the face mesh by a stable asset manifest entry; do not assume the character is a single mesh.
4. Verify the generated face mesh morph target order against the source GLB target names. Qt binds `Model.morphTargets` by target position, not by target name.
5. Generate explicit QML Model/MorphTarget bindings for the validated face mesh and bind each weight to the matching AvatarPresentationBridge property.
6. Keep RuntimeLoader available for unrigged user-selected previews until the conversion pipeline and face mesh are validated.

The Balsam conversion and runtime binding are not yet implemented by this document change. A successful GLB structural validation alone does not prove that Balsam preserved the face mesh, morph target order, skeleton, or textures.


## Semantic Balsam binding adapter

The generated Balsam QML contains explicit `Model.morphTargets` arrays. For the current female reference asset, the semantic face controls are split across two face meshes:

- `Face_Morphs`: `morphTarget102` through `morphTarget107` map in order to the two eye blinks, two brow-down controls and two inner-brow-up controls.
- `FaceLower_Morphs`: `morphTarget111` through `morphTarget116` map in order to the two smile controls, two frown controls, jaw opening and lip pucker.

`tools/bind_balsam_avatar_morphs.py` adds root properties and `MorphTarget.weight` bindings to this generated QML. It fails closed if any expected generated target is missing, duplicated or already has a weight binding. The mapping is specific to the current generated asset and must be revalidated whenever the source GLB or Balsam output changes.

This adapter is a generation step, not yet the complete application runtime integration. The generated component and its mesh resources still need to be packaged into the Qt QML module and instantiated by the avatar view. No audio-derived viseme synchronization is implied.

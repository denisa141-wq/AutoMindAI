# Ara 3D Gen export validation — AutoMindAI

Date: 2026-12-17
Upstream CLI: Ara 3D Gen 0.9.0
Workflow: GitHub Actions run 50123029799
Artifact: ara3dgen-disposable-character-2 (7-day retention)
Source PR: #295 (merged)

## Executed result

The CI workflow generated a disposable character preset named "The Soldier" with medium detail and idle/walk/run clips. The first generation downloaded and checksum-checked approximately 48.6 MB of character data, then generated the character in approximately 3.9 seconds.

Observed CLI output:
- Character height: 178 cm
- Triangle count: 48,422
- GLB: 6,969,776 bytes
- FBX: 6,447,164 bytes
- Both files were present and non-empty.

The GLB was downloaded and independently parsed as glTF 2.0:
- 1 mesh
- 71 nodes
- 1 skin
- 69 joints in the skin
- 680 morph target entries across mesh primitives
- 3 animation clips

The CI structural check passed for valid GLB header/JSON, a non-empty skin, morph targets, and at least three animation clips. The FBX check currently confirms only that the exported file exists and is non-empty; it has not yet been parsed or imported into Blender/Unreal.

## Compatibility conclusion

Ara's generated skeleton has 69 joints in this tested export. It is not the canonical Meta MHR-126 skeleton. The morph target count and names also have not been proven to match the MHR-72 expression channel contract. Therefore:

- Do not use this character as a replacement for the production MHR avatar.
- Do not transfer skin weights between the 69-joint Ara rig and MHR-126.
- Do not assume its morph targets can drive AvatarFaceAnimationComponent or MhrExpressionRuntimeComponent.
- Retain the output as a disposable NPC / retargeting / import test asset only.

## Next validation

1. Parse FBX independently and compare FBX and GLB skeletons, bind poses, geometry bounds, material slots, animation clips and morph target names.
2. Inspect the exported character in Blender from front/side/back and verify skin deformation at shoulders, elbows, wrists, hips, knees, ankles, fingers, jaw and eyes.
3. Test animation retargeting on a disposable skeleton only.
4. Test Unreal import only when a configured UE environment is available. The UE 5.6 editor test remains WAIVED / NOT RUN, not passed.
5. Keep all generated assets in CI artifacts or a staging folder until licensing and visual acceptance are complete.

## Protected production invariants

The Meta MHR v1.0.1 126-joint production rig, hierarchy, bind pose, geometry, morph target names, skin weights and existing face animation components remain unchanged. No Ara runtime dependency or generated character has been added to the production runtime.

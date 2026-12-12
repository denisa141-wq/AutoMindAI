# Existing AutoMindAI avatar baseline — preservation record

Baseline inspected from AutoMindAI 0.27.0 local audit archive and main-source archive. Existing components include:
- assets/avatar_rig_manifest.json: current 12-channel runtime morph manifest and required joint names.
- src/avatar/avatar_controller.hpp/.cpp: existing emotion and facial controller.
- tools/create_assistant_glb.py: procedural first-pass GLB generator; explicitly not a scanned or photorealistic human.
- tools/validate_avatar_glb.py, tools/generate_avatar_morph_manifest.py and tools/bind_balsam_avatar_morphs.py.
- Existing anatomy documentation and tests.

No existing file was overwritten. The new 18-channel contract is additive and separate. The legacy 12-channel runtime manifest is not silently rewritten. No GLB, GLTF, FBX or OBJ character model was present in the inspected archives, so no claim is made that an Ara/MakeHuman model was imported or that its deformations were verified against existing anatomy.
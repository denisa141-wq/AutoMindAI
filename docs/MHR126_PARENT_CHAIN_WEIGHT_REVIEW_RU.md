# MHR-126 parent-chain Skin Weight coverage

This diagnostic consumes the canonical read-only Blender inventory for official MHR LOD0. It distinguishes a deform-enabled bone with no direct positive influence but weighted descendants from a zero-influence bone whose descendant chain also has no weighted bones.

Observed in the current inventory: 26 deform-enabled bones have no direct body_mesh influence. Eleven have weighted descendants in the same armature hierarchy; fifteen do not. Examples include foot, arm and leg parent segments on the first category. Tongue, eye and null/helper chains appear in the second category. These are structural observations only, not anatomical conclusions.

The tool validates the 126-bone count, parent references and hierarchy acyclicity. It never writes to the FBX, armature, bind pose, mesh, vertex groups or Skin Weights. It does not create missing weights. A zero-weight parent can still be an important transform in the chain, and a chain with no weighted descendants may belong to another mesh/LOD or an export/control contract.

Run:
```bash
python tools/analyze_mhr126_parent_chain_weights.py --input mhr_126_deformation_inventory.json --out mhr126_parent_chain_weight_review.json
```

# MHR source FBX files

Place the unmodified licensed source files `lod0.fbx` through `lod6.fbx` in this directory.

These files are intentionally not fabricated or replaced with generated geometry. They are not included in the Stage 3 source-code pull request because the repository transfer channel used for this change supports UTF-8 source files only. Add the originals through the repository's approved large-file process (prefer Git LFS), preserving the accompanying MHR license and attribution.

Expected source rig: seven LOD FBXs. The source compatibility audit reports 126 bones per LOD, consistent hierarchy, 100 vertex groups, and 117 shape keys. Those audit facts do not substitute for running the Blender and UE 5.6 import checks.

# Oral geometry export audit

This audit is a structural gate for the exported GLB, not a substitute for visual review. The canonical node names are:

- `AM_Teeth_Upper`, `AM_Teeth_Lower`
- `AM_Gums_Upper`, `AM_Gums_Lower`
- `AM_Tongue`, `AM_Mouth_Cavity`

The lower dental and gum nodes must be descendants of native MHR `c_jaw`. Upper teeth and gums must descend from `c_head` or `c_teeth`. The tongue is required as a separate mesh; its actual deformation is checked with pose renders, not inferred from node presence.

Run:

```bash
python tools/audit_oral_geometry.py path/to/licensed_avatar.glb --report oral-geometry-audit.json
```

Exit code 0 means the structural contract passed. Exit code 1 means one or more oral mesh nodes or attachment relationships are missing. Exit code 2 means the input could not be read or is malformed.

The current repository tree contains no GLB/GLTF/FBX/Blend production asset. Therefore no claim of completed dental geometry or successful jaw/tongue deformation is made. This check is ready to run when the licensed avatar export is supplied. Keep MHR-126, source weights, facial rig and bind transforms unchanged.

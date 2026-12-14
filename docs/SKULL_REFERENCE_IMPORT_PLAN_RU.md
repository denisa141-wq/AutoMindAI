# Skull reference import plan — AutoMindAI

Status: reference asset intake only; geometry and license audit pending.

## Scope

Add a separate cranial/facial skeleton reference without replacing the Meta MHR v1.0.1 LOD0 head mesh or changing its 126-joint rig.

The user previously supplied two STL files in Dropbox metadata:
- `SKULL_CRANIAL_MAXILLA.stl` — reported size 41,478,484 bytes.
- `SKULL_MANDIBLE.stl` — reported size 3,785,484 bytes.

The file names and metadata are known. The STL payloads have **not** been opened or inspected in this work pass. The first file's exact anatomical contents must not be inferred from its name alone.

## Reference organization

Create a separate Blender collection:

`REFERENCE_EXTERNAL_ANATOMY/USER_SKULL_PENDING`

Keep the two source files as separate source objects. Do not merge the mandible into the cranium. Keep the original source meshes immutable; use disposable duplicates for any display transforms.

Suggested semantic labels, pending mesh inspection:
- `SKULL_CRANIAL_MAXILLA` — черепная коробка и верхнечелюстная область (состав меша не подтверждён).
- `SKULL_MANDIBLE` — нижняя челюсть / Mandibula (состав меша не подтверждён).

## Required validation before Blender placement

1. Obtain the exact two source files and verify archive/file integrity and SHA-256.
2. Identify STL encoding (binary or ASCII), triangle count, vertex bounds, finite coordinates, degenerate triangles, duplicate facets and watertightness.
3. Establish linear units, axis orientation, handedness and origin from source documentation or accompanying metadata. Do not infer these from visual appearance.
4. Measure dimensions in source units and only then convert to millimetres.
5. Inspect anatomical completeness and landmarks: glabella, nasion, bregma, vertex, opisthocranion, bilateral zygion, orbitale, porion, gonion, menton, dental/alveolar region and mandibular condyles. Mark unavailable landmarks as missing; do not fabricate them.
6. Verify occlusion/articulation between the mandibular condyles and temporal fossae only after both meshes are in a confirmed common coordinate frame.
7. Render front, left, right, top, bottom and oblique views from the imported reference collection and save a reproducible report.

## Independent public reference candidate

The official BodyParts3D LSDB Release 4.0 catalog is a separate possible source for skull verification:
- Skull / cranial and facial bones: FMA46565.
- Mandible: FMA52748.
- Official download: https://dbarchive.biosciencedbc.jp/en/bodyparts3d/download.html
- Current LSDB download license: CC BY 4.0, with required attribution to the Database Center for Life Science.

This license applies to the current LSDB distribution, **not automatically to the user-supplied STL pair**. The supplied pair's own provenance and license remain unknown until their originating source is identified. Do not redistribute those files in the repository or commercial build until rights are confirmed.

## Rig and deformation safeguards

- MHR-126, source FBX, bind pose, hierarchy, skin weights and facial animation remain unchanged.
- No new MHR joints are created by this reference import.
- No parenting, constraints, skinning, weight transfer or runtime deformation.
- Jaw articulation may be evaluated only on a disposable preview rig after the source meshes' frame and landmarks are verified. It must not replace the existing facial animation or jaw controls.

## Current status

- File names and reported byte sizes recorded from prior Dropbox metadata.
- STL geometry not inspected in this pass.
- Source license and coordinate frame unknown.
- No skull mesh has been downloaded, imported, transformed, or committed.
- This document records the safe intake plan only.

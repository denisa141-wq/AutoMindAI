# MHR-126 muscle registry loader

## Purpose
The registry is metadata describing approximate rig segment coverage. It is not a map of anatomical origins, insertions, entheses, joint centers, or calibrated attachment coordinates.

## Runtime
Add `UMhrMuscleBindingRegistryComponent` to the actor that owns the primary MHR skeletal mesh. Assign `TargetMesh`, then call `LoadRegistry`. The default relative paths resolve from the Unreal project's directory to the repository-level `assets/` directory in the supplied sample layout; projects with another layout must set both paths explicitly.

A successful load requires:
- exactly 126 canonical names in the catalog;
- exactly 126 raw bones in the target SkeletalMesh;
- exact, case-sensitive equality of the mesh bone-name set and canonical catalog;
- schema v2, MHR v1.0.1 LOD0, and 26 unique registry entries;
- two distinct canonical segment names per entry;
- all records explicitly marked as coarse segment proxies with pending surface-landmark review.

The component publishes the new records only after every check succeeds. On any failure it clears stale data and returns validation errors.

## Safety boundary
`CanDriveDeformation()` always returns false. The component does not write to the skeletal mesh, reference pose, bone hierarchy, geometry, animation, or Skin Weights. Do not feed `segment_bones` into `MuscleSystem` as physical attachment points. Actual muscle origins and insertions require Blender surface-landmark calibration on a disposable copy, followed by deformation and UE5.6 validation.

## Legacy data
Schema v1 fields `origin_bone` and `insertion_bone` were semantically misleading because the referenced MHR bones are only coarse segments. Schema v2 replaces them with `segment_bones`. The biceps proximal coverage segment is corrected from clavicle to upper arm; this is still not an anatomical origin.

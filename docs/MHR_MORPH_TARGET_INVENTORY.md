# MHR morph target inventory

This audit reads the POSITION deltas from the canonical MHR GLB without changing the source asset.

## Counting convention

The GLB contains 117 morph targets named `shape_0` through `shape_116`. Blender reports 118 shape keys when its neutral Basis key is included. These are compatible counts, not a missing or extra facial target.

The inventory reports the number of vertices with nonzero POSITION deltas, maximum displacement and RMS displacement for each target. It also checks sparse accessor indices, accessor bounds, vertex counts and finite values.

## Safety boundary

The tool does not infer facial semantics from generic target names. It does not rename targets, bind them to ARKit/MetaHuman channels, edit geometry, or alter the MHR-126 skeleton, bind pose or skin weights. Semantic mapping requires visualized per-target deformation and independent review.

## Current artifact observation

The inspected CI GLB has one mesh, 75,666 base POSITION vertices, 126 skin joints and 117 morph targets. A separate Blender FBX report records 73,639 mesh vertices and 118 shape keys including Basis. The morph count difference is explained by the Basis convention; the vertex-count difference is not assumed to be equivalent and remains a separate FBX-versus-GLB representation check.

# AutoMindAI — head, neck and skeleton production specification

Status: implementation contract for the next avatar asset; not a claim that the production mesh or skeleton has already been built.

## Identity authority

Use `assets/avatar_identity_profile.json` as the sole visual identity source:
- adult female;
- silver hair `#C2C7CF`, cool graphite-silver roots `#777E89`;
- grey-blue irises `#8FAFC4`;
- cool ash/taupe eyebrows `#777985`;
- realistic skin and the black AutoMindAI technical jacket with restrained blue accents.

The rig manifest defines controls and validation requirements only. It must not redefine the appearance.

## Asset scope

First deliverable: a production-quality head, neck and shoulder asset. Full body, hands and detailed clothing simulation are a later extension. Do not use the current stylized GLB as the final head or face.

Required head geometry:
- clean facial topology with edge loops around eyes, mouth, nostrils and jaw;
- separate eyeball, cornea/iris material regions, upper/lower eyelids, teeth and mouth interior;
- anatomically plausible ears, nose wings, lips, chin, cheek and jaw transitions;
- deformation-friendly topology at neck/head junction and shoulders;
- no visible seams, intersecting facial surfaces or stretched polygons in the approved expression range.

## Skeleton hierarchy contract

Use a humanoid hierarchy with a single root and stable parent-child transforms. The following is a semantic target hierarchy; the imported MetaHuman skeleton may use engine-specific bone names and must be mapped through an adapter rather than renamed destructively.

```text
root
└── pelvis
    └── spine_01
        └── spine_02
            └── spine_03
                └── neck_01
                    └── neck_02
                        └── head
                            ├── eye_l
                            ├── eye_r
                            ├── jaw
                            ├── hair_front_01
                            │   └── hair_front_02
                            ├── hair_side_l_01
                            │   └── hair_side_l_02
                            ├── hair_side_r_01
                            │   └── hair_side_r_02
                            └── hair_back_01
                                └── hair_back_02
```

For the minimum head-and-shoulders test asset, pelvis and spine may be omitted only if the asset is explicitly marked `head_shoulders_only`; neck and head must remain connected and deformable. Eye joints control gaze, jaw joint controls gross jaw rotation, and facial morphs/MetaHuman curves handle fine facial expression and speech.

## Facial control division

- Bones: head/neck orientation, eye gaze, jaw hinge, optional hair secondary motion.
- Morph targets or MetaHuman face curves: eyelids, brows, cheeks, lips, jaw fine deformation, tongue and visemes.
- Do not drive the same face deformation simultaneously from two independent writers.
- Keep emotion and speech as separate input layers; combine them once in the final face adapter.
- Clamp normalized facial weights to [0, 1] and reject NaN/Infinity.
- Use timestamped visemes; audio amplitude may supplement jaw motion but cannot replace phoneme timing.

## Skin, eyes and hair

Skin uses PBR base color, roughness variation, normal detail and subsurface scattering. Avoid wax/plastic highlights. Eye material must use the profile grey-blue color and physically plausible sclera, iris fibres, limbal ring and corneal highlight. Hair must have strand-level tonal variation, natural silver shading and non-chrome specular response. Eyebrows attach to the head surface and use the cool ash/taupe profile color.

## Validation gates

1. Validate mesh scale, forward axis, origin, transforms and non-zero mesh bounds.
2. Validate skeleton parent graph: one root, no cycles, no disconnected required joints.
3. Validate bind pose and skin weights; no single vertex should be unintentionally influenced by unrelated face/hair joints.
4. Test head yaw/pitch/roll and neck transitions without shoulder tearing.
5. Test eye convergence, independent gaze and blink closure without eyeball clipping.
6. Test jaw opening, smile, frown, pucker, cheek puff and all required visemes independently and in combinations.
7. Test hair motion at rest and during head turns; reject scalp penetration and unstable oscillation.
8. Render front, profile and three-quarter views under neutral white lighting; compare against the approved identity reference.
9. Record asset source, author, license, source project, engine version and export settings.
10. Run UE 5.6 Win64 Development and Editor builds, then a real in-editor runtime test with the selected licensed character.

## Acceptance

The asset is not production-ready until all required validation gates pass on the actual mesh in UE 5.6. A valid JSON manifest, successful plugin compilation or successful GLB load alone is not sufficient. If the licensed MetaHuman source project is unavailable, report the asset gate as blocked rather than substituting an unlicensed model.

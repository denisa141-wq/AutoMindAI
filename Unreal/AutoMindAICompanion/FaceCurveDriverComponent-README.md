# Face curve driver (archive integration)

The archive's configurable face-curve mapping and smoothing idea has been adapted to the existing AutoMindAI companion protocol. It does not replace the current WebSocket client or protocol implementation.

## Add to an avatar

1. Add `UFaceCurveDriverComponent` to the avatar actor or MetaHuman character Blueprint.
2. Ensure the face skeletal mesh component is named `Face`, or set `FaceMeshComponentName` to the actual component name.
3. For MetaHuman, leave `bApplyAsMorphTargets` disabled. In the Face Animation Blueprint, read `GetFaceCurves()` and connect the values to a `Modify Curve` node.
4. For a skeletal mesh that uses morph targets with the same names as the configured mappings, enable `bApplyAsMorphTargets`.
5. Replace the suggested curve names and weights with names verified against the actual rig.

## Data flow

The component subscribes to `UCompanionClientSubsystem::OnAvatarState`, accepts only the current versioned envelope's `payload.emotion` object, requires all eight channels to be finite numbers, clamps values to [0, 1], and smooths changes with `FMath::FInterpTo`. Multiple channels targeting one curve are added and clamped to [0, 1].

The default MetaHuman curve names are unverified starting suggestions, not a guaranteed mapping for every MetaHuman version. The component unsubscribes during EndPlay. No alternate protocol or mock host is introduced.

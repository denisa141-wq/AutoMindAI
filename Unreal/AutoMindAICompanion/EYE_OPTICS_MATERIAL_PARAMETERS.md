# UE5 eye optics material driver

This component is the runtime parameter bridge for the canonical avatar's grey-blue eyes. It does not generate eye meshes or a production shader. The eye mesh/material must be authored with these parameters:

| Parameter | Type | Purpose |
|---|---|---|
| IrisBaseColor | Vector | Grey-blue iris base tint, driven from identity profile `#8FAFC4` |
| ScleraTint | Vector | Natural warm off-white sclera |
| PupilDiameter | Scalar | Normalized pupil aperture, 0.28–0.82 |
| IrisFiberStrength | Scalar | Radial iris-fibre visibility |
| LimbalRingStrength | Scalar | Dark outer iris ring |
| ScleraVesselStrength | Scalar | Subtle scleral vessel visibility |
| CorneaWetness | Scalar | Corneal highlight/wet-look intensity |
| CorneaRoughness | Scalar | Corneal micro-roughness |

Attach UEyeOpticsMaterialComponent to the avatar actor and assign the eye SkeletalMeshComponent. If EyeMaterialSlots is empty, all mesh material slots receive dynamic instances; otherwise only listed slots are changed. Prefer separate iris/sclera/cornea material slots or a single authored master material that consumes all parameters.

The identity profile is the single source of truth: grey-blue iris color `#8FAFC4`. Convert sRGB values to linear color space before assigning Unreal material vector parameters; do not copy the hex value directly as linear RGB. Verify the appearance under neutral white lighting and ensure it remains visibly grey-blue rather than saturated blue.

Call SetAmbientLuminance(normalizedValue, true) with a permitted host-side luminance estimate. The component does not access a camera, screen pixels, or ambient sensors. Call SetAmbientLuminance(0, false) when the estimate is unavailable; the controller smoothly returns to the neutral pupil size. Brightness mapping is intentionally bounded and smoothed.

Important: a material parameter bridge cannot create true corneal refraction or a physical pupil aperture by itself. The authored UE material must implement the corresponding shader graph/HLSL, use suitable eye geometry, and configure cornea translucency/refraction where supported. Verify the exact MetaHuman mesh slots and material instance parameters in the target asset before visual sign-off.

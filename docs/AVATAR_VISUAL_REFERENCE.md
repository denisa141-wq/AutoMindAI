# AutoMindAI — visual reference for the female 3D assistant

> Search key for future chats: **AUTOMINDAI_AVATAR_VISUAL_REFERENCE**

This document records the user's approved visual target, based on the eight reference images supplied in the project conversation on 2026-12-08.

## Required appearance

- Photorealistic adult female digital human; not a cartoon, low-poly model, or simple procedural placeholder.
- Long, voluminous, wavy chestnut-brown hair with natural strand detail and secondary motion.
- Natural human facial proportions, warm realistic skin with subtle texture and subsurface scattering, expressive brown eyes, detailed eyelids, eyebrows, lips, and teeth.
- Black fitted technical jacket/uniform with restrained electric-blue illuminated accents and a clearly visible AutoMindAI chest logo.
- Automotive diagnostic laboratory / workstation environment with dark monitors and blue technical UI elements.
- Preserve the same identity, facial structure, hairstyle, clothing, and overall styling across all expressions and sessions.

## Required expression range

The reference set establishes these states:
1. Neutral, attentive face with direct eye contact.
2. Gentle natural smile.
3. Open-mouth laugh with head tilt and coordinated cheek/eye movement.
4. Sadness / crying, including closed eyes, tears, hand-to-face gesture, and downturned expression.
5. Soft reassuring smile.
6. Concern / empathy with raised inner brows and moist eyes.

Expressions must be smoothly blended, not switched as unrelated static pictures. Add natural blinking, eye gaze, subtle head motion, breathing, and upper-body gestures.

## Technical implementation requirements

- Use a production-quality rigged 3D human asset with a complete facial rig / blendshapes (including eye lids, brows, cheeks, jaw, lips and visemes), not a single portrait texture.
- Preserve and extend the current 12 semantic morph channels in `assets/avatar_rig_manifest.json`.
- Drive facial animation from the emotion engine and real speech phoneme/viseme timing. A generic speech amplitude may supplement but must not be presented as true lip sync.
- Include head/neck/eye and body animation; hair and cloth secondary motion where performance permits.
- Use Unreal Engine 5 as the intended high-fidelity avatar runtime target; keep the current Qt 3D preview/build path usable during development.
- Optimize quality and performance for the target Windows PC, with scalable quality settings.

## Acceptance criteria

- The avatar clearly reads as the same woman as the supplied reference set.
- Face, hair, eyes, skin, clothing and proportions are realistic at normal desktop viewing size.
- Neutral, smile, laugh, sadness/crying and empathy states are recognizably distinct and blend naturally.
- Spoken audio drives synchronized visemes; no claim of completed speech sync until tested with recorded audio/video.
- Do not replace the target with a stylized procedural fallback and call it complete. If the high-quality asset is unavailable, clearly label the fallback as temporary.

## Current implementation caveat (2026-12-08)

The repository's current Blender-generated GLB is a first-pass procedural/stylized asset, not the photorealistic target. The Qt rig and 12 semantic facial channels are groundwork only. A larger camera framing does not satisfy the visual target. The reference images are in the originating ChatGPT project conversation; this document records their specification, not binary copies of the images.

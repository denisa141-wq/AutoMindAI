# Assistant profile contract

`AssistantProfile` is the stable settings contract between the core and future
UI/voice components.

- `assistant.name`: visible assistant name.
- `assistant.language`: language/locale tag, e.g. `ru-RU`.
- `assistant.avatar_gender`: `male`, `female`, `neutral`.
- `assistant.avatar_style`: `realistic-3d`, `stylized-3d`, `2d`, `minimal`.
- `assistant.avatar_portrait` (desktop presentation preference): `classic` or `cyber`. This selects the bundled 2D portrait asset only; it does not change the assistant identity, voice, memory, avatar rig, or 3D model.
- `assistant.voice_id`: voice-engine-specific voice key.
- `assistant.voice_style`: `calm`, `neutral`, `technical`, `friendly`.
- `assistant.communication_style`: `technical`, `concise`, `detailed`, `friendly`.
- `assistant.speech_enabled`: `true` or `false`.

These are preferences, not rendering assets. The desktop onboarding/profile screen edits
these fields. A matching 3D model and TTS voice are supplied by separately managed
assets and engines.

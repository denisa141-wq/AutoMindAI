# Assistant profile contract

`AssistantProfile` is the stable settings contract between the core and future
UI/voice components.

- `assistant.name`: visible assistant name.
- `assistant.language`: language/locale tag, e.g. `ru-RU`.
- `assistant.avatar_gender`: `male`, `female`, `neutral`.
- `assistant.avatar_style`: `realistic-3d`, `stylized-3d`, `2d`, `minimal`.
- `assistant.voice_id`: voice-engine-specific voice key.
- `assistant.voice_style`: `calm`, `neutral`, `energetic`, `soft`.
- `assistant.communication_style`: `technical`, `concise`, `detailed`, `friendly`.
- `assistant.speech_enabled`: `true` or `false`.

These are preferences, not rendering assets. A future onboarding screen will edit
these fields. A matching 3D model and TTS voice must be supplied by separately
licensed assets and engines.

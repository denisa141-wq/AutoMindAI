# AutoMindAI application backup integration

The desktop backup controller seeds its allowlist with durable user data when its source root is the standard AutoMindAI AppData directory.

Included paths:
- `data/chat_history.json` — saved conversation history.
- `data/memory.bin` and `data/knowledge.bin` — local memory and knowledge stores.
- `data/memory_revisions.log` — memory revision journal.
- `user-settings.ini` — AI provider preference flags.
- `avatar_models/assistant_avatar.glb` or `.gltf` — imported assistant model.

Paths that do not exist yet remain registered, so the watcher can detect their later creation. Existing paths are checked to reject symlinks, non-regular files and paths resolving outside the application data directory.

The backup key directory, raw credentials, model downloads/caches, temporary files, executable binaries and the installation directory are intentionally excluded. The app-data allowlist is seeded automatically, but automatic snapshot creation remains opt-in: the user must enable the existing automatic-backup switch. The backup destination remains separate from the source directory.

The user can re-run **Add AutoMindAI data** in the backup page after a future application update adds another managed data file. This integration does not yet include external diagnostic project folders, ECU/Flash/EEPROM workspaces, user-selected DAMOS/A2L collections or cloud/device synchronization; those require explicit additional roots or a separately designed multi-root backup policy.


## Known application-profile boundary

The assistant identity/voice/profile fields are currently persisted by `ProfileController` to the configured `config/default.ini` path beside the application. That installation-side file is intentionally not pulled into the AppData snapshot allowlist in this change, because it may be under a protected installation directory and may contain deployment-specific settings. Moving the user-editable profile into AppData and backing it up is a separate migration task. The current backup integration therefore protects chat, local memory/knowledge, revision history, the AI preference file and the imported avatar model, but it does not yet claim to protect every application setting.

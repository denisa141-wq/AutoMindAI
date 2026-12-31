# AutoMindAI 0.4.0 — Stage 5 memory integration

## Implemented
- Added persistent HTTPS Memory Gateway URL setting.
- Kept Memory Gateway bearer token encrypted using its dedicated Android Keystore alias.
- Added Android settings UI for the PostgreSQL/Qdrant Memory Gateway.
- Integrated bounded memory retrieval into the chat request path.
- Local SQLite notes are searched first using bounded keyword terms.
- Optional remote semantic search is performed against the authenticated Memory Gateway.
- Retrieved context is capped at eight notes and 8,000 characters before being added to the model prompt.
- Remote memory errors are isolated: the chat continues using local context or the original prompt.
- Existing SQLite remains available offline and remains the local source of truth.

## Verification
- Speech Gateway tests: 6 passed.
- Memory Gateway tests: 5 passed.
- Total server tests: 11 passed.
- Python compileall: exit code 0.
- Android/Kotlin compilation: not run; Android toolchain is unavailable in this environment.
- Android device test and live PostgreSQL/Qdrant end-to-end: not run.
- Live semantic embeddings/inference: not verified; server deployment and model availability are required.

## Important boundary
This stage connects memory retrieval to chat. Automatic synchronization of newly created local SQLite notes into PostgreSQL/Qdrant is not yet implemented. It requires a stable UUID mapping for local note IDs and conflict-safe sync/tombstone handling; do not map SQLite integer IDs directly to UUIDs.
No GitHub operations performed. No intermediate Git commit created.

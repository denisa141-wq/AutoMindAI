# Self-Evolution Engine — runtime/resource gate

The desktop runtime publishes an atomic schema-version-2 `runtime-status.json` heartbeat every five seconds to the evolution state directory. The default directory is `~/.automindai/evolution`; `AUTOMINDAI_EVOLUTION_STATE_DIR` can override it. The Python daemon must use the same path through `--state` or the same environment variable.

The Python gate accepts work only when the heartbeat is fresh (15-second maximum age), the app is active and configured, there has been no user input for 60 seconds, no chat/diagnostic work is active, ResourceGovernor reports normal pressure, and the selected RuntimeProfile explicitly permits heavy background work. That permission additionally requires known CPU load at or below 25%, at least 4 GiB free RAM, at least 1 GiB free dedicated GPU memory, normal thermal state, external power, and battery-saver telemetry confirming it is off. Unknown hardware/resource state fails closed. The heartbeat is atomically published and read with symlink, file-type, size, timestamp, and schema validation.

The heartbeat is a resource-scheduling signal, not an authorization boundary. Owner approval for source installation remains a separate Ed25519 signature. Namespace sandbox availability must be verified independently on Linux/WSL2 before starting the evolution daemon.

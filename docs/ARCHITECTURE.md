# AutoMindAI core architecture

## Application lifecycle

The application loads INI configuration, optionally loads native plugins, resolves module dependencies, initializes modules, waits for a stop request, and shuts modules down in reverse initialization order. The executable exposes `--help`, `--version`, and `--check-config`; Ctrl+C requests graceful shutdown.

## Module contract

Each module has a stable ID, optional dependency IDs, `initialize()`, and non-throwing `shutdown()`. Dependencies are resolved before any module initializes. Missing dependencies and cycles stop startup before module initialization begins.

## Plugin ABI v1

A plugin is a native shared library (`.dll`, `.so`, or `.dylib`) exporting `automindai_get_plugin_api_v1`. The returned `AutomindaiPluginApiV1` table contains an ABI version, factory/destructor, metadata accessors, and lifecycle callbacks. The interface passes only fixed-width integers, C strings, buffers, sizes, and opaque pointers across the ABI boundary.

The host retains a shared handle to each library for the complete lifetime of its plugin instance. The instance is destroyed before the library is unloaded. Plugin libraries are discovered in deterministic filename order. A malformed or unloadable library stops the load operation; already created module objects remain owned by the registry and are destroyed when it is cleared.

Native plugins run in-process with the host's permissions. The plugin directory must be trusted. This mechanism provides modularity, not a security sandbox. Automatic loading is disabled by default.

## Command-line shell

The current shell provides basic entry-point commands for help, version reporting, and configuration validation. It is not yet a graphical UI. The core API is intended to be reused by the future unified desktop interface.

## Safety and future extension points

Vehicle communication, ECU writing, firmware updates, immobilizer-related functions, and coding workflows require explicit authorization, confirmation, backups, and recoverable operations. AI-generated code or calibration changes must not be applied directly without validation and user approval.

## Desktop presentation layer (0.7.0)

The Qt Quick desktop target is an optional presentation layer. It depends on the existing core configuration contract and exposes assistant profile settings through a QML controller. Qt is optional at configure time so the core remains buildable on systems without Qt. The presentation layer must not perform ECU writes or privileged vehicle operations directly; future automotive services should remain in core/service modules with explicit validation and user confirmation.


## Context-aware assistant interaction modes

The conversation engine routes each user turn into diagnostics, programming or social
interaction. Explicit automotive intent takes priority over programming and social
cues; programming intent takes priority over social cues. Ambiguous messages preserve
the current mode to avoid unnecessary switching. The selected mode contributes a
short instruction to the model context; it does not change the assistant identity,
profile, voice or avatar.

The initial router is deliberately conservative and text-based. Camera, facial
expression, gaze and voice-prosody signals are not implemented by this change.
Any future camera input must be opt-in, visibly indicated, processed only while
permission is active, and must not silently record or upload video. Mood inference
must be treated as uncertain, not as a fact about the user.

The restriction on unsolicited social interjections during active work is a
temporary behavior policy that may be revised only after measured intent-routing
quality improves and the user approves the change. Safety checks, confirmation for
high-impact actions, and privacy controls are permanent constraints and cannot be
disabled by autonomous model training.

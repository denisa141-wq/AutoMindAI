# Desktop UI foundation

## Structure

- `src/gui/main.cpp`: Qt application entry point, configuration path selection and system-tray lifecycle.
- `src/gui/tray_controller.*`: system-tray icon, restore action, and explicit full-exit action.
- `src/gui/profile_controller.*`: QML-facing assistant profile model, validation, and atomic persistence.
- `src/gui/chat_controller.*`: AI chat lifecycle, provider setup, persisted conversation history and asynchronous requests.
- `src/gui/avatar_presentation_bridge.*`: platform-neutral avatar presentation state exposed to QML.
- `qml/Main.qml`: single-window navigation shell, first-run profile setup, dashboard, full chat and collapsible AI-agent dock.
- `qml/Avatar3D.qml`: optional Qt Quick 3D preview with a procedural fallback and optional local GLB/GLTF loading.

## Main window layout

The desktop shell uses three regions:

1. Left navigation for overview, diagnostics, ECU/firmware, knowledge, assistant, chat and settings.
2. Central workspace for the selected application page.
3. Right AI-agent dock. It is expanded by default and can be collapsed to a narrow launcher, hidden completely, or shown again from the main-window header. Hiding the dock only hides its UI and releases the dock's visual layout space; it does not cancel an in-flight chat request, stop the chat worker thread, or clear conversation history. The dock contains the avatar presentation, current assistant activity/status, a quick command field and a link to the full chat.

The dock submits messages through the same `ChatController` and `ConversationEngine` as the full chat screen. It is not a second AI engine and does not create a separate conversation history. The chat worker runs independently of the dock's visibility, so closing the dock does not interrupt an already submitted request. The dock can be collapsed or hidden to give the central workspace more room.

## Windows system tray

The desktop application creates a system-tray icon when the operating system reports that a tray is available. The window's **В системный трей** command hides the main window without terminating the process. Closing the main window also hides it to the tray while the tray is available. A single or double click on the tray icon restores the window; the tray context menu offers **Открыть AutoMindAI** and **Полностью закрыть**. Full exit is explicit through the tray menu. If the environment has no system tray, the normal window-close behavior remains available. The tray icon uses a standard Qt computer icon until a dedicated AutoMindAI icon asset is added.

## First launch and profile

`assistant.setup_completed` defaults to `false`. The setup screen is shown until the user saves a valid profile. Saving writes `assistant.setup_completed = true`. Later launches open the overview; the profile remains editable from the sidebar.

The profile stores the assistant name, avatar style and gender, language, communication style, voice metadata, speech-enabled preference and optional local GLB/GLTF model URL. Voice metadata is configuration only until a speech engine is integrated.

## Persistence and security boundaries

The profile controller updates only the `assistant.*` keys it owns. Other key/value settings and comment lines are retained. The updated file is committed through `QSaveFile` to avoid leaving a partially written configuration after an interrupted save.

The chat controller keeps conversation history in the application data directory. Provider credentials are read from the `AUTOMINDAI_API_KEY` environment variable and are not written to the settings file.

## Current limitations

- The right dock is a UI surface for the existing conversation engine; it is not yet a multi-step autonomous task executor.
- The built-in 3D preview is procedural geometry, not a production-quality rigged human character.
- An imported GLB/GLTF is displayed by Qt Quick 3D RuntimeLoader, but its facial morph targets and bones are not yet driven by the avatar state bridge.
- Voice capture, speech synthesis, audio playback and audio-derived phoneme/viseme lip synchronization are not implemented.
- The avatar's current speaking/working animation is a visual activity indicator and must not be presented as real audio lip sync.
- The diagnostics, ECU and knowledge pages remain incomplete workflows.

## Build validation

The Qt target is compiled by `.github/workflows/qt-build.yml` on Ubuntu 24.04 and Windows 2022 using Qt 6.8.3. The workflow compiles the QML module, which catches QML syntax and resource packaging errors.


## Avatar runtime stage

The Qt Quick 3D avatar component exposes the runtime model load state and the loader's diagnostic error string. A selected local GLB/GLTF is rendered through Qt 6.8 RuntimeLoader; if it is absent or fails to load, the procedural preview remains available. The preview has a subtle idle/head motion and automatic blinking. The blink animation currently affects the procedural fallback only; imported GLB facial morph targets and joints are not yet driven by the bridge. The imported model currently receives only the parent presentation motion. This is an intentional intermediate step, not a claim of completed facial rig control or audio lip synchronization.

Qt Quick 3D 6.8 already supports `MorphTarget` and `Model.morphTargets`. The limitation is that `RuntimeLoader` exposes the loaded asset as a Node and does not provide a supported QML API to enumerate its child Models and attach morph targets dynamically. The planned Qt 6.8-compatible path is therefore an offline Balsam import: convert the validated GLB to Qt Quick 3D `.mesh` assets, preserve/verify morph-target order against `assets/avatar_rig_manifest.json`, then instantiate explicit QML `Model` objects with `MorphTarget` entries bound to the avatar bridge. Do not assume one GLB always maps to one mesh; the importer output and face-mesh identity must be inspected. Keep RuntimeLoader as the fallback for unrigged preview models.

## Built-in DTC decoding command

The chat controller handles an explicit `decode-dtc:` prefix locally through the built-in Diagnostics agent. Enter four-hex-digit SAE DTC values separated by spaces or commas, for example `decode-dtc: 0301 0100`. This path decodes supplied bytes only; it does not connect to an ECU, read live vehicle data, clear codes, or issue diagnostic commands. Other chat messages continue through the configured model provider.

## Facial pose channels (intermediate adapter)

The platform-neutral avatar controller now converts the eight emotion channels and the speaking amplitude into twelve normalized facial pose weights matching `assets/avatar_rig_manifest.json`: independent eye blinks, brow lowering/raising, smile/frown, jaw opening and lip pucker. The Qt bridge exposes these values as read-only QML properties, and unit tests cover emotion mapping, range limits and speech gating.

This is a data/adapter milestone only. Qt 6.8 RuntimeLoader still does not expose a supported way for this bridge to discover and drive morph targets inside an imported GLB. The values are not yet applied to the imported mesh, and jaw opening from the current speech level is not audio-derived phoneme/viseme lip sync. A Qt 6.8-compatible asset conversion/runtime binding remains required before enabling visible morph animation.

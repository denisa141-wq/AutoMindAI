# Desktop UI foundation — updated in 0.8.1

## Structure

- `src/gui/main.cpp`: Qt application entry point and configuration path selection.
- `src/gui/profile_controller.*`: QML-facing assistant profile model, validation, and atomic persistence.
- `qml/Main.qml`: single-window navigation shell, first-run setup, dashboard, and editable assistant profile.

## First launch

`assistant.setup_completed` defaults to `false`. The setup screen is shown until the user saves a valid profile. Saving writes `assistant.setup_completed = true`. Later launches open the overview; the profile remains editable from the sidebar.

## Persistence

The profile controller updates only the `assistant.*` keys it owns. Other key/value settings and comment lines are retained. The updated file is committed through `QSaveFile` to avoid leaving a partially written configuration after an interrupted save.

## Deliberate non-claims

The avatar previews are simple vector-style placeholders. They are not 3D models. Voice IDs/styles are profile metadata only; no speech engine is bundled. Automotive sections are navigation placeholders and do not communicate with vehicles or ECUs yet.


## Build validation

The Qt target is compiled by `.github/workflows/qt-build.yml` on Ubuntu 24.04 and Windows 2022 using Qt 6.8.3. The workflow compiles the QML module, which catches QML syntax and resource packaging errors.

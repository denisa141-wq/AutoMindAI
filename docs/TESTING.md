# AutoMindAI test and verification entry points

This repository contains first-party tests, historical snapshots, vendored
projects, server services with overlapping Python package names, and Blender
runtime scripts. A plain `pytest` must not recursively import every nested
`test_*.py` file: doing so imports backups and vendored tests, and loads the two
server services' separate `app` packages into one Python process.

## Default first-party Python suite

From the repository root:

```sh
python -m pytest -q
```

The root `pytest.ini` selects `tests/`, `tools/tests/`, `tools/validation/`,
`tools/integration/`, and `training_engine/tests/`. It excludes historical
`backups/`, `.local-backups/`, vendored `third_party/` tests, build output, and
Blender-only runtime scripts. The first-party Python suite does not prove that
external runtimes or platform SDKs are installed or functioning.

## Server gateway suites

The Memory Gateway and Speech Gateway each provide an `app` Python package.
Run them in separate working directories so Python imports the intended service:

```sh
(cd server/memory_gateway && python -m pytest -q tests)
(cd server/speech_gateway && python -m pytest -q tests)
```

Install each service's own `requirements.txt` before running its tests in a
clean environment.

## Blender runtime tests

`tests/blender/` exercises Blender's real `bpy` and `bmesh` runtime. Run each
script with a supported Blender executable rather than the system Python:

```sh
blender --background --factory-startup --python tests/blender/test_exact_vertex_weld_runtime.py
blender --background --factory-startup --python tests/blender/test_provisional_attachment_runtime.py
```

## C++ core and CTest

With CMake, Ninja, and a C++20 compiler installed:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

When Qt 6.2+ is unavailable, CMake can still configure and build the portable
core/CLI, but it does not build the Qt GUI or execute QML runtime checks. The
full GUI gate requires the project's supported Qt components.

## Android

The Android gates require the configured JDK, Gradle wrapper distribution,
Android SDK/build-tools, and any project-required NDK components. From
`android/` run the `verifyAndPublish*Artifact` tasks documented in
`tools/ARTIFACT_REGISTRY.md`. A successful Gradle task is not a substitute for
installing and exercising the APK on a physical or emulated device.

# Changelog

## 0.5.1
- Validate semantic configuration values in both startup and `--check-config`.
- Resolve relative plugin directories against the selected configuration file.
- Add RAII cleanup to `Application` and make shutdown logging idempotent.
- Replace `std::jthread` with `std::thread` in the signal watcher.
- Contain plugin destroy callback exceptions during cleanup.
- Require the build system to provide `AUTOMINDAI_VERSION` rather than silently using an old fallback.
- Add CI workflow for Linux and Windows Debug/Release builds and tests.

## 0.5.0
- Runtime loading of native plugin libraries through a versioned C ABI.
- Optional plugin auto-loading from configuration.
- CLI commands for help, version, and configuration validation.

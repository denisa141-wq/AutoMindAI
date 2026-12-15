# Changelog

## 0.4.0
- Added declared module dependencies.
- Added deterministic dependency resolution before module startup.
- Added clear errors for missing dependencies and dependency cycles.
- Preserved reverse-order shutdown and rollback using actual initialization order.
- Applied compiler warning flags to the application, core library, and tests.
- Added architecture and build documentation.

## 0.3.0
- Integrated INI configuration into application startup.
- Added a persistent application lifecycle and graceful stop request.
- Hardened module registration and initialization rollback.
- Replaced side-effecting assertions in tests with always-active checks.


## 0.5.0
- Added cross-platform dynamic library loading for native plugins.
- Added versioned C ABI v1 for plugin factories and lifecycle callbacks.
- Added optional startup plugin discovery via configuration (disabled by default).
- Added CLI commands for help, version, and config validation.
- Added a test plugin and loader integration tests.

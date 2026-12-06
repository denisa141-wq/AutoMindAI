Place trusted AutoMindAI native plugin libraries in this directory when `modules.autoload = true` is enabled. Plugin libraries must implement ABI v1 from `src/plugins/plugin_api.h`. Native plugins run in-process with the application's permissions; do not place unreviewed libraries here.

## Security boundary

The current ABI v1 loader loads native libraries into the AutoMindAI process. Such
libraries execute with the application's operating-system permissions and can read
or modify process memory, access files, and use the network. ABI validation is not
security isolation. Only load code that has been reviewed and is trusted.

A future untrusted-extension system must use a separate worker process with an
explicit IPC protocol, a permission/capability allowlist, user approval for
sensitive operations, resource limits, and operating-system sandboxing where
available. A confirmation dialog alone is not a sandbox and cannot make an
in-process native library safe.

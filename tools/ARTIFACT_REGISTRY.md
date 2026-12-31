# AutoMindAI artifact registry

The Qt build catalog and platform build adapters share one per-user registry.
The default path is:

- Windows: `%APPDATA%/AutoMindAI/build-artifacts`
- macOS: `~/Library/Application Support/AutoMindAI/build-artifacts`
- Linux: `$XDG_DATA_HOME/automindai/build-artifacts`, or `~/.local/share/automindai/build-artifacts`

Set `AUTOMINDAI_ARTIFACT_REGISTRY_DIR` to override the path consistently for
the CMake build, Android Gradle and the desktop application. Android Gradle also
accepts `-PautomindaiArtifactRegistryDir=/absolute/path` when the environment
variable is not set; choose the same directory in the Qt menu in that case.
The Qt menu has a **Папка реестра** control and stores a manually selected
location in its INI settings.

## Build generations and channels

Every integrated build reserves a build ticket before it produces an artifact.
The registry stores the latest started ticket for each platform/channel pair.
An output can become current only when its ticket is still the latest ticket for
that channel and its verification gate passes. Thus a slower, older build cannot
replace a newer build that has already started. A failed or pending new build
never removes the last verified current artifact.

Android packages use independent channels so a debug APK does not replace a
release APK or release AAB:

- `android:debug-apk`
- `android:release-apk`
- `android:release-aab`

Desktop builds use `<platform>:desktop`. Older Stage40/41 records without a
channel remain readable. On the first new build for a platform, its legacy
platform-only current pointer is migrated to a channel inferred from the
existing artifact filename (`app-debug.apk`, `app-release.apk`, `.aab`, or a
Desktop executable). No artifact file or history record is deleted. Channels
are stored in the same schema version.

Artifact records include a build-ticket suffix in their ID. This retains
separate provenance entries even when two build generations produce byte-for-
byte identical outputs. The payload itself is deduplicated by its SHA-256 path.

## Automatic Android registration

The Android Gradle Plugin exposes assembleDebug, assembleRelease and
bundleRelease as aggregate tasks. They have no outputs of their own and can
report UP-TO-DATE even when the packaging dependency produced an APK/AAB in
the same invocation. Therefore the build-ticket hooks are attached lazily to
the output-producing tasks packageDebug, packageRelease and
packageReleaseBundle, not to those aggregate tasks.

The corresponding ticket is reserved before packaging. The finalizer inspects
the packaging task state after it completes: an UP-TO-DATE packaging task is
not registered again and its ticket is closed as cancelled, so an old file
left in build/outputs is not presented as a newly produced artifact. A
FROM-CACHE result is registered because Gradle restored the output into the
current build directory; an actually executed packaging task is registered as
well. A failed packaging task closes its ticket as failed.

The `verifyAndPublishDebugApkArtifact`,
`verifyAndPublishReleaseApkArtifact` and
`verifyAndPublishReleaseAabArtifact` tasks run the relevant packaging task,
Android unit tests and lint. They reserve their own verification ticket only
after all dependencies have succeeded; only then can the exact output be
registered as `passed` and update its channel's current pointer. An up-to-date
APK can be deliberately re-verified without claiming that Gradle rebuilt it.

```sh
cd android
./gradlew assembleDebug
./gradlew verifyAndPublishDebugApkArtifact
./gradlew verifyAndPublishReleaseApkArtifact
./gradlew verifyAndPublishReleaseAabArtifact
```

Registry failures are logged and do not interrupt APK compilation; in that case
the build output is not published to the catalog. This keeps the build usable
when the optional catalog directory is unavailable without falsely promoting
an old package.

## Desktop registration

A CMake Qt desktop target reserves a ticket at `PRE_LINK` and registers the
newly linked executable as `pending` at `POST_BUILD`. The explicit
`verifyAndPublishDesktopArtifact` target reserves a fresh verification ticket,
runs CTest, and only then registers the exact executable as `passed`. Linux and
macOS extensionless executable files are supported.

```sh
cmake --build build --parallel
cmake --build build --target verifyAndPublishDesktopArtifact
```

A failed CTest command prevents the publication command from running. The
previous verified desktop artifact remains current.

## Status and integrity rules

- `pending`: the build produced a non-empty artifact; verification is incomplete.
- `failed`: the candidate failed validation; it remains in history.
- Closed build tickets (`failed`, `cancelled`, `published`, or `superseded`) are immutable; a delayed registration cannot reopen one or promote a failed/cancelled run.
- `passed`: the caller's configured validation gate succeeded. A passed but
  superseded build is retained in history and cannot change the current pointer.
- `current`: an index to the latest-started build that passed its configured gate.

The registry copies each artifact using bounded 1 MiB streaming, re-hashes the
copy, uses atomic JSON replacement and an inter-process lock, and never removes
older successful artifacts. Version and channel strings are constrained to safe
filename characters. Malformed registry data is rejected without overwriting
it. Previous Stage40/41 records remain readable.

The Qt menu polls the registry every two seconds and when its page is opened.
It displays platform and channel separately, keeps debug/release package streams
separate, and shows superseded successful builds only in history. Files are
checked for existence and recorded size; SHA-256 is calculated by the registry
at registration time rather than repeatedly in the UI, which avoids re-reading
very large packages on every refresh.

A `passed` status means the configured automated gate passed. It does not imply
that a human manually tested installation on every supported device or OS.

# AutoMindAI QA tools

Run from the project root (Python 3):

- `python tools/qa/check_apk.py path/to/app.apk [other.apk ...]`
  Checks ZIP integrity, binary Android manifest, DEX checksums, ABI, permissions,
  and signature evidence. If Android Build Tools `apksigner` is installed, it
  also performs cryptographic APK signature verification. Without `apksigner`,
  the script reports that signature verification was not performed.
- `python tools/qa/run_apk.py path/to/app.apk`
  Installs and launches the APK on a connected Android device using `adb`,
  then checks that the process remains alive for 10 seconds. This is a smoke
  test, not a complete UI or functional test.
- `python tools/qa/check_pe.py path/to/file.exe [other files ...]`
  Inspects PE architecture, imports, ASLR/DEP flags, signature presence, and
  writable+executable sections. It does not cryptographically verify Authenticode.
- `python tools/qa/ci.py --once [--config Release|Debug]`
  Runs CMake configure, build, and CTest in the current directory. Run it from
  a directory containing `CMakeLists.txt`. For offline llama.cpp builds, set
  `AUTOMINDAI_LLAMA_CPP_SOURCE_DIR` to a complete, already-verified local
  llama.cpp source checkout.

Do not treat a successful static APK/PE inspection as proof that the app works
on a device. Keep device smoke tests and runtime integration tests separate.

DeepSys engine bundle
=====================

The repository may ship a zero-byte placeholder `deepsys.exe` so `cargo tauri build`
can run without a prior CMake build; replace it with a real Release binary before
shipping an installer:

  copy build\Release\deepsys.exe overlay\src-tauri\resources\deepsys.exe

Or run from repo root:  scripts\Prepare-OverlayRelease.ps1

The overlay installer packs this file next to the app and starts it in the
background when the overlay launches (unless port 8765 is already in use).

Override path at runtime with environment variable DEEPSYS_EXE.

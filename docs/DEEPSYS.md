# DeepSys

**Install, build, and run (shipping checklist):** see the repository **[README.md](../README.md)**.

## What it is

DeepSys is a **Windows 10/11 (x64)** system introspection tool: a **C/C++ backend** talks directly to **Win32 / NT-style APIs** (no WMI in the hot path), aggregates metrics on a fixed interval (default **1 s**), serializes a single JSON snapshot, and pushes it over **WebSocket** (`/ws`). An optional **React** dashboard (Vite + Recharts) reads that stream for live charts and tables.

It is aimed at the same mindset as **performance tooling / engine-style diagnostics**: low-level counters, streaming telemetry, and a thin visualization layer.

### Major components

| Area | Role |
|------|------|
| **Core** (`core/`) | CPU (`GetSystemTimes`), memory (`GlobalMemoryStatusEx`), processes (`EnumProcesses`, `GetProcessTimes`, `GetProcessMemoryInfo`), disk volumes (`GetDiskFreeSpaceEx`, optional `IOCTL_DISK_PERFORMANCE`), network interfaces (`GetIfTable2`). |
| **API** (`api/`) | JSON serializer; **Mongoose** HTTP + WebSocket server; optional static hosting of the built React app from `frontend/dist`. |
| **Elite / optional** | **DXGI** output frame statistics (`IDXGIOutput::GetFrameStatistics`) for compositor-level timing; **Microsoft Detours** hooks on `CreateFileA` / `CreateFileW` **inside the DeepSys process** (demonstrates API hooking; not global system-wide tracing). |
| **Frontend** (`frontend/`) | Full-page React dashboard: charts + tables (same WebSocket stream). |
| **Overlay** (`overlay/`) | **Tauri 2** + React **floating HUD**: always-on-top, transparent glass bar; compact metrics + expandable telemetry, pulse + mini heatmap; connects to the same `/ws` endpoint. |

### Third-party licenses (short)

- **Mongoose** (embedded HTTP/WebSocket): **GPLv2** (commercial license available from the vendor). Linking affects distribution choices.
- **Microsoft Detours** (`third_party/Detours-4.0.1`): **MIT** (see `LICENSE.md` in that tree).

---

## How to build and run

### Backend

1. Install **CMake** and **Visual Studio** (Desktop development with C++, MSVC x64).
2. Ensure **Microsoft Detours** is present at `third_party/Detours-4.0.1` (see repository layout after extraction from the [official release](https://github.com/microsoft/Detours)).
3. Configure and build:

```powershell
cd f:\Workspace\DeepSys
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

4. Run `build\Release\deepsys.exe` (path may vary with your generator).

### Environment variables

| Variable | Purpose |
|----------|---------|
| **`DEEPSYS_WEB_ROOT`** | Absolute or relative path to a directory containing **`index.html`** (typically `frontend/dist`) so `http://host:port/` serves the dashboard instead of the stub page. |
| *(none)* | If unset, the executable tries several relative paths such as `frontend/dist` for auto-detection. |

### Frontend (dashboard)

```powershell
cd f:\Workspace\DeepSys\frontend
npm install
npm run dev
```

- **Development**: Vite serves on port **5173** and **proxies** `/ws` to `http://127.0.0.1:8765`, so start **`deepsys.exe` first**, then open the dev URL Vite prints.
- **Production**: `npm run build`, then either set **`DEEPSYS_WEB_ROOT`** to `frontend/dist` or run **`deepsys.exe`** from a working directory where `frontend/dist` is discoverable. Open **`http://127.0.0.1:8765/`** — the UI uses **`ws(s)://<host>/ws`** automatically when served from the same origin.

Optional CMake target (if `npm` is on `PATH`):

```powershell
cmake --build build --target deepsys_dashboard
```

### Floating overlay (premium HUD)

Prerequisites: **Rust** (stable, via rustup), **Microsoft Edge WebView2** (standard on Windows 11), **Node.js** for the UI build.

```powershell
cd f:\Workspace\DeepSys\overlay
npm install
npm run tauri:dev
```

- **Development**: start **`deepsys.exe`** yourself (WebSocket **8765**). Vite proxies **`/ws`** like the main dashboard. The Tauri host can spawn a bundled **`deepsys.exe`** when present under `src-tauri/resources/` (see below); if nothing is listening on **8765**, it tries to start that binary **without a console window** (`CREATE_NO_WINDOW`). When you exit the overlay, it **terminates only the child process it started** (not a pre-existing manual `deepsys.exe`).
- **Installed build**: copy **`Release\deepsys.exe`** over `overlay\src-tauri\resources\deepsys.exe` before packaging (replace the optional zero-byte placeholder). Run **`scripts\Prepare-OverlayRelease.ps1`** from the repo root after a CMake Release build to copy the engine, build the web UI, and run **`cargo tauri build`**. The NSIS installer targets **per-user** install (`currentUser`), bundles **`resources/deepsys.exe`**, and adds normal **Start Menu** shortcuts (Tauri/NSIS defaults). **Desktop shortcut** is typically optional in NSIS; enable or add via installer customization if you want it on every install.
- **Start at login**: optional **Appearance → Start with Windows** uses **`tauri-plugin-autostart`** (registry-based on Windows). This starts the **overlay** at boot; the overlay then starts **DeepSys** if port **8765** is free.
- **Overrides**: set **`DEEPSYS_EXE`** to an absolute path to use a different engine binary (advanced).
- The window is **frameless, transparent, always on top**, and **draggable** from the top strip (`data-tauri-drag-region`). Use **More / Less** to expand the card; the shell resizes via the Tauri window API.
- **Visuals**: themes, **CPU pulse**, spark bars, heat strip, alerts/bottleneck hints.

`overlay/` is independent of `frontend/` so the full dashboard and the HUD can evolve separately.

---

## JSON protocol (WebSocket)

Each tick broadcasts one UTF-8 JSON object (minified), roughly:

- **`type`**: `"system_stats"`
- **`cpu`**, **`memory`**, **`disk`**, **`network`**, **`processes`**
- **`display`**: DXGI-derived timing (`valid`, `present_total`, `refresh_total`, `presents_per_sec`, `sync_refreshes_per_sec`)
- **`file_activity`**: array of `{ "path", "api" }` from Detours (only events from **this process**)

Consumers should tolerate unknown future fields.

---

## What you can do with it

- **Monitor** host CPU, RAM, per-process CPU/working set, disk space and coarse disk I/O counters, and per-interface network octets (cumulative).
- **Stream** the same snapshot to multiple WebSocket clients (e.g. browser + scripts).
- **Host** the React dashboard from the same port as telemetry for a single-process deployment.
- **Run** the **Tauri overlay** as a minimal always-on-top HUD while a full browser dashboard stays optional.
- **Inspect elite panels**:
  - **Display timing**: approximate **presents per second** and **sync refresh** rate from DXGI output statistics — useful for desktop/compositor behavior, **not** a substitute for per-game FPS (see tools like PresentMon for ETW-based app-specific metrics).
  - **File hooks**: see **CreateFile** paths triggered **by DeepSys itself** (JSON writes, loading web root files, etc.). System-wide per-process file tracing would require ETW, a filter driver, or injected DLLs — out of scope here.

---

## Limitations (by design)

- **Polling interval** is intentionally **≥ 1 s** to keep overhead low.
- **Some PIDs** cannot be opened (`ACCESS_DENIED`); they are skipped.
- **File hooks** are **in-process only** (Detours on the running executable).
- **WMI** is avoided in collectors for latency reasons.

---

## Future extensions (ideas)

- Kernel driver or ETW sessions for **global** file and GPU timelines.
- Remote multi-node aggregation over the WebSocket protocol.
- GPU adapters via DXGI/D3D without blocking the main loop.

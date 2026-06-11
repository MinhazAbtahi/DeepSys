# DeepSys

Windows **10/11 x64** real-time system telemetry: native **C/C++** collectors, **JSON** over **WebSocket**, optional **React** dashboard and **Tauri** floating overlay.

| Deliverable | Role |
|-------------|------|
| **`deepsys.exe`** | Core engine + HTTP/WebSocket on **port 8765** (`/ws`, optional static UI). |
| **`frontend/`** | Full-page dashboard (Vite + React). |
| **`overlay/`** | Always-on-top transparent HUD (Tauri + React). |

Architecture details and JSON fields: **[docs/DEEPSYS.md](docs/DEEPSYS.md)**.

---

## Prerequisites (install once)

| Requirement | Used for |
|-------------|----------|
| **Windows 10 or 11 (64-bit)** | Host OS |
| **Visual Studio 2022** (workload: **Desktop development with C++**) or Build Tools + MSVC v143 + Windows SDK | Building `deepsys.exe` |
| **CMake ≥ 3.20** | Configure/generate (optional: ships with VS “CMake tools”) |
| **Git** | Clone / vendor fetch |
| **Node.js 18+** and **npm** | Dashboard (`frontend/`) and overlay (`overlay/`) |
| **Rust (stable)** via [rustup](https://rustup.rs/) | Overlay installer (`cargo`, `tauri build`) |
| **Microsoft Edge WebView2** | Tauri overlay runtime (preinstalled on most Windows 11 systems) |

**Third-party source trees** (must be present before CMake configure):

1. **Detours 4.0.1** → extract under **`third_party/Detours-4.0.1/`** so `src/detours.cpp` exists ([releases](https://github.com/microsoft/Detours/releases)).
2. **Mongoose** → place **`mongoose.c`** / **`mongoose.h`** in **`third_party/mongoose/`** ([upstream](https://github.com/cesanta/mongoose)).

CMake will **fail fast** with a clear message if either tree is missing.

---

## Build the backend (shipping binary)

From a **Developer PowerShell for VS** or any shell where `cmake` and MSVC are available:

```powershell
cd path\to\DeepSys
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Output (single-config generators):

- **`build\Release\deepsys.exe`**

Or use the helper script:

```powershell
.\scripts\Build-Release.ps1
```

Optional: build the dashboard static assets into `frontend/dist`:

```powershell
.\scripts\Build-Release.ps1 -WithDashboard
```

---

## Run (minimal — telemetry only)

1. Start the engine (stay in repo root if you rely on auto **`frontend/dist`** detection):

   ```powershell
   .\build\Release\deepsys.exe
   ```

2. Defaults:
   - **HTTP + WebSocket:** `http://127.0.0.1:8765/` — WebSocket path **`/ws`**
   - Sample interval: **1 second**

3. Quick checks:
   - Browser: `http://127.0.0.1:8765/` (stub help page if dashboard not built)
   - Console WebSocket (browser DevTools):

     ```javascript
     new WebSocket("ws://127.0.0.1:8765/ws").onmessage = e => console.log(JSON.parse(e.data).cpu);
     ```

---

## Run with the full dashboard (browser UI)

**Terminal A — backend**

```powershell
cd path\to\DeepSys
$env:DEEPSYS_WEB_ROOT = "$(Resolve-Path .\frontend\dist)"
.\build\Release\deepsys.exe
```

Build `frontend/dist` first:

```powershell
cd frontend
npm install
npm run build
cd ..
```

Then open **`http://127.0.0.1:8765/`** — the SPA connects to **`ws://127.0.0.1:8765/ws`** automatically.

**Terminal B — hot reload dev (optional)**

```powershell
cd frontend
npm install
npm run dev
```

Start **`deepsys.exe` first**; Vite (**5173**) proxies **`/ws`** to **8765**.

---

## Run the floating overlay (Tauri HUD)

Requires **Rust** + **Node**.

```powershell
cd path\to\DeepSys\overlay
npm install
npm run tauri:dev
```

Run **`deepsys.exe` first**. Dev server proxies `/ws` to the backend.

**Production installer for the overlay**

1. Add a square **PNG** (e.g. **1024×1024**) logo as `overlay/app-icon.png`.
2. Generate icons and build:

   ```powershell
   cd overlay
   npm install
   npx tauri icon app-icon.png
   npm run tauri:build
   ```

3. Enable bundling in `overlay/src-tauri/tauri.conf.json` (`bundle.active`, targets such as **NSIS**) as needed for distribution.

---

## Environment variables

| Variable | Meaning |
|----------|---------|
| **`DEEPSYS_WEB_ROOT`** | Directory containing **`index.html`** (built dashboard). Overrides auto-detection of `frontend/dist`. |

---

## Troubleshooting

| Issue | What to try |
|-------|-------------|
| **`cmake` not found** | Open **VS Developer PowerShell**, or install CMake and add it to `PATH`. |
| **CMake error: Detours / Mongoose missing** | Restore `third_party/` trees (see Prerequisites). |
| **Port 8765 in use** | Stop the other process or change `ws_listen_port` in `main.c` and rebuild. |
| **`deepsys.exe` won’t start (VCRUNTIME)** | Install **Microsoft Visual C++ Redistributable** for VS 2022 (x64). |
| **Dashboard blank** | Ensure `frontend/dist` exists and **`DEEPSYS_WEB_ROOT`** points at it, or run from repo root with auto-detect. |
| **Overlay won’t connect** | Confirm **`deepsys.exe`** is running; test `ws://127.0.0.1:8765/ws`. Install **WebView2**. |

---

## Licensing notes

- **Mongoose** is **GPLv2** (commercial licensing available from Cesanta). Distribution of binaries that link Mongoose has GPL implications—plan accordingly.
- **Microsoft Detours** is **MIT** (see `third_party/Detours-4.0.1/LICENSE.md`).

---

## Repository layout (high level)

```
DeepSys/
├── CMakeLists.txt          # Native build
├── main.c
├── core/                   # Collectors (CPU, memory, …)
├── api/                    # JSON + WebSocket (Mongoose)
├── hooks/                  # Detours file hooks
├── frontend/               # React dashboard
├── overlay/                # Tauri HUD
├── third_party/            # Mongoose, Detours (you vendor these)
├── docs/DEEPSYS.md         # Deep dive + protocol
└── scripts/Build-Release.ps1
```

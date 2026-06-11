# Requires: CMake Release build of deepsys.exe, Node/npm, Rust, WebView2.
# Copies the native engine into the Tauri bundle resources, builds the web UI, then runs `cargo tauri build`.
$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$DeepSys = Join-Path $RepoRoot "build\Release\deepsys.exe"
$Overlay = Join-Path $RepoRoot "overlay"
$DestDir = Join-Path $Overlay "src-tauri\resources"
$DestExe = Join-Path $DestDir "deepsys.exe"

if (-not (Test-Path $DeepSys)) {
  Write-Error "Missing $DeepSys — configure and build the C++ target first (Release)."
}

New-Item -ItemType Directory -Force -Path $DestDir | Out-Null
Copy-Item -LiteralPath $DeepSys -Destination $DestExe -Force
Write-Host "Copied engine to $DestExe"

Push-Location $Overlay
try {
  npm run build
  Push-Location src-tauri
  try {
    cargo tauri build
  } finally {
    Pop-Location
  }
} finally {
  Pop-Location
}

Write-Host "Done. Installer output under overlay\src-tauri\target\release\bundle\"

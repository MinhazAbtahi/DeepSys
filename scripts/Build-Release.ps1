#Requires -Version 5.1
<#
.SYNOPSIS
  Configure and build the DeepSys native backend (Release | x64).

.PARAMETER Generator
  CMake generator (default: Visual Studio 17 2022).

.PARAMETER WithDashboard
  If set, runs npm install && npm run build in frontend/ after the native build.
#>
param(
  [string]$Generator = "Visual Studio 17 2022",
  [switch]$WithDashboard
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if (-not $cmake) {
  Write-Error "cmake not found on PATH. Install CMake or use 'Visual Studio Developer PowerShell'."
}

Write-Host "==> CMake configure ($Generator, x64)"
& cmake -B build -G $Generator -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "==> Build Release"
& cmake --build build --config Release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$exe = Join-Path $Root "build\Release\deepsys.exe"
if (Test-Path $exe) {
  Write-Host "OK: $exe"
} else {
  Write-Warning "Expected output not found at $exe (generator may use a different output path)."
}

if ($WithDashboard) {
  $npm = Get-Command npm -ErrorAction SilentlyContinue
  if (-not $npm) {
    Write-Warning "npm not found; skipping dashboard build."
    exit 0
  }
  Set-Location (Join-Path $Root "frontend")
  & npm install
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  & npm run build
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  Write-Host "OK: frontend/dist (set DEEPSYS_WEB_ROOT or run deepsys from repo root for auto-detect)"
}

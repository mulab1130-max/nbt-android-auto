# One-click Windows builder for the BMW HU_NBT freeware release package (ZIP + optional EXE).
param(
    [switch]$Full,
    [string]$Base = "",
    [switch]$NoExe,
    [switch]$SkipPull,
    [string]$Out = ""
)
$ErrorActionPreference = 'Stop'
Set-ExecutionPolicy -Scope Process Bypass

$aa = Split-Path $PSScriptRoot
$diag = Join-Path (Split-Path $aa) 'nbt-f11-diag'
if (-not (Test-Path $diag)) {
    throw "Sibling repository not found: $diag"
}

if (-not $SkipPull) {
    Write-Host '=== [1/4] Syncing repositories ===' -ForegroundColor Cyan
    git -C $aa pull --ff-only
    if ($LASTEXITCODE) { throw 'nbt-android-auto git pull failed' }
    git -C $diag pull --ff-only
    if ($LASTEXITCODE) { throw 'nbt-f11-diag git pull failed' }
}

if ($Full) {
    Write-Host '=== [2/4] Full universal QNX build (no NBT_F11_CID) ===' -ForegroundColor Cyan
    Remove-Item Env:NBT_F11_CID -ErrorAction SilentlyContinue
    Push-Location $aa
    try {
        py scripts\build_all.py
        if ($LASTEXITCODE) { throw 'scripts\build_all.py failed' }
    } finally { Pop-Location }
}

Write-Host '=== [3/4] Building MOST2-LIVE & diag binaries ===' -ForegroundColor Cyan
Push-Location $diag
try {
    & "$diag\build_most.ps1"
    & "$diag\build_qnx.ps1"
    & "$aa\scripts\build_f11_most2.ps1"
} finally { Pop-Location }

$manifestPath = Join-Path $aa 'installer\payload\manifest.json'
if (-not $Base -and -not (Test-Path $manifestPath)) {
    $latest = Get-ChildItem (Join-Path $aa 'dist\BMW_NBT_Free_Release_*.zip') -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($latest) {
        $Base = $latest.FullName
        Write-Host "[NOTE] Using base release archive: $Base" -ForegroundColor Yellow
        Write-Host '[NOTE] Run with -Full for a universal fresh-install build without f11_cid restriction.' -ForegroundColor Yellow
    } else {
        throw 'No installer\payload\manifest.json or dist\BMW_NBT_Free_Release_*.zip found. Re-run with -Full.'
    }
}

Write-Host '=== [4/4] Packaging one-click freeware release ===' -ForegroundColor Cyan
$pkgArgs = @((Join-Path $aa 'tools\build_release_package.py'), '--most2')
if ($Base) { $pkgArgs += @('--base', $Base) }
if ($Out) { $pkgArgs += @('--out', $Out) }

if (-not $NoExe) {
    py -m PyInstaller --version *> $null
    if ($LASTEXITCODE -eq 0) {
        $pkgArgs += '--exe'
    } else {
        Write-Host '[WARN] PyInstaller not installed; building ZIP only. Install with: py -m pip install pyinstaller' -ForegroundColor Yellow
    }
}

py @pkgArgs
if ($LASTEXITCODE) { throw 'build_release_package.py failed' }
Write-Host 'Done.' -ForegroundColor Green

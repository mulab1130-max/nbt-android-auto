param(
    [Parameter(Mandatory = $true)]
    [string]$CsvPath,
    [string]$UsbDrive = '',
    [string]$OutPath = (Join-Path $PSScriptRoot '..\build\speedcam\cameras.bin'),
    [string]$PrevBin = '',
    [int]$Date = [int](Get-Date -Format 'yyyyMMdd')
)

$ErrorActionPreference = 'Stop'
$scriptPy = Join-Path $PSScriptRoot 'build_speedcam_db.py'
$pyArgs = @($scriptPy, '--csv', $CsvPath, '--out', $OutPath, '--date', "$Date")
if ($PrevBin -and (Test-Path $PrevBin)) {
    $pyArgs += @('--prev', $PrevBin)
}

Write-Host "[1/2] Converting CSV -> F11C v1 cameras.bin ..."
& py -3 @pyArgs
if ($LASTEXITCODE -ne 0) { throw "Conversion failed (exit=$LASTEXITCODE)" }

$srcHash = (Get-FileHash -Path $OutPath -Algorithm SHA256).Hash.ToLower()

if (-not [string]::IsNullOrWhiteSpace($UsbDrive)) {
    $root = $UsbDrive.TrimEnd('\', '/') + '\'
    if (-not (Test-Path $root)) { throw "USB drive not found: $root" }
    $dst = Join-Path $root 'cameras.bin'
    $tmp = "$dst.tmp"
    Write-Host "[2/2] Copying to USB: $dst ..."
    Copy-Item -Path $OutPath -Destination $tmp -Force
    $dstHash = (Get-FileHash -Path $tmp -Algorithm SHA256).Hash.ToLower()
    if ($dstHash -ne $srcHash) {
        Remove-Item -Force -ErrorAction SilentlyContinue $tmp
        throw "SHA-256 mismatch after copy ($dstHash != $srcHash)"
    }
    Move-Item -Path $tmp -Destination $dst -Force
    Write-Host "DONE: $dst verified (SHA-256: $dstHash)"
    Write-Host "Plug USB into BMW NBT; nbt_cluster auto-syncs within 10 seconds."
} else {
    Write-Host "[2/2] No -UsbDrive specified. Built file ready at: $OutPath (SHA-256: $srcHash)"
}

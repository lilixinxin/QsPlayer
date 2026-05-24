param(
    [string]$AppDir = "$PSScriptRoot\..\dist\QsPlayer\bin"
)

$ErrorActionPreference = "Stop"

$ExePath = Join-Path $AppDir "QtFfmpegPlayer.exe"
if (-not (Test-Path $ExePath)) {
    throw "QtFfmpegPlayer.exe was not found. Run scripts\build-windows.ps1 first."
}

& $ExePath

param(
    [string]$QtDir = $env:QT_DIR,
    [string]$VcpkgRoot = $env:VCPKG_ROOT,
    [string]$Generator = "Ninja",
    [string]$Config = "Release"
)

$ErrorActionPreference = "Stop"

function Assert-Command($Name) {
    if (-not (Get-Command $Name -ErrorAction SilentlyContinue)) {
        throw "Command '$Name' was not found. Install it first, then open a new terminal."
    }
}

function Assert-Directory($Path, $Name) {
    if (-not $Path -or -not (Test-Path $Path)) {
        throw "$Name was not found. Pass -$Name or set the matching environment variable."
    }
}

$ProjectRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$BuildDir = Join-Path $ProjectRoot "build"
$DistDir = Join-Path $ProjectRoot "dist\QsPlayer"

Assert-Command cmake
Assert-Directory $QtDir "QtDir"
Assert-Directory $VcpkgRoot "VcpkgRoot"

$ToolchainFile = Join-Path $VcpkgRoot "scripts\buildsystems\vcpkg.cmake"
$VcpkgExe = Join-Path $VcpkgRoot "vcpkg.exe"
$QtBin = Join-Path $QtDir "bin"
$WinDeployQt = Join-Path $QtBin "windeployqt.exe"
$VcpkgBin = Join-Path $VcpkgRoot "installed\x64-windows\bin"

if (-not (Test-Path $ToolchainFile)) {
    throw "vcpkg toolchain file was not found: $ToolchainFile"
}

if (Test-Path $VcpkgExe) {
    & $VcpkgExe install ffmpeg:x64-windows
}

cmake -S $ProjectRoot -B $BuildDir -G $Generator `
    -DCMAKE_BUILD_TYPE=$Config `
    -DCMAKE_TOOLCHAIN_FILE=$ToolchainFile `
    -DCMAKE_PREFIX_PATH=$QtDir

cmake --build $BuildDir --config $Config
cmake --install $BuildDir --config $Config --prefix $DistDir

$ExePath = Join-Path $DistDir "bin\QtFfmpegPlayer.exe"
if (-not (Test-Path $ExePath)) {
    throw "Build succeeded, but the player executable was not found: $ExePath"
}

if (Test-Path $WinDeployQt) {
    & $WinDeployQt --release --multimedia $ExePath
} else {
    Write-Warning "windeployqt.exe was not found. Qt DLLs may need to be copied manually."
}

if (Test-Path $VcpkgBin) {
    $ffmpegDlls = @(
        "avcodec-*.dll",
        "avformat-*.dll",
        "avutil-*.dll",
        "swresample-*.dll",
        "swscale-*.dll"
    )

    foreach ($pattern in $ffmpegDlls) {
        Get-ChildItem $VcpkgBin -Filter $pattern -ErrorAction SilentlyContinue |
            Copy-Item -Destination (Split-Path -Parent $ExePath) -Force
    }
} else {
    Write-Warning "vcpkg FFmpeg bin directory was not found. FFmpeg DLLs may need to be copied manually."
}

Write-Host ""
Write-Host "Done."
Write-Host "Run: $ExePath"

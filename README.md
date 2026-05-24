# QsPlayer

A small Qt 6 desktop player powered by FFmpeg. It supports opening common media files, audio output, video display, play/pause, stop, seeking, and a duration/position display.

## Dependencies

- CMake 3.20+
- A C++17 compiler
- Qt 6 with `Widgets` and `Multimedia`
- FFmpeg development libraries:
  - `libavformat`
  - `libavcodec`
  - `libavutil`
  - `libswscale`
  - `libswresample`

## Windows

Recommended setup:

- Install Visual Studio 2022 with "Desktop development with C++".
- Install Qt 6 for MSVC 2022 64-bit.
- Install CMake and Ninja.
- Install vcpkg.

Set these environment variables, or pass them to the script:

```powershell
$env:QT_DIR = "C:\Qt\6.7.3\msvc2022_64"
$env:VCPKG_ROOT = "C:\dev\vcpkg"
```

Build and package:

```powershell
.\scripts\build-windows.ps1
```

The packaged app will be written to:

```text
dist\QsPlayer\bin\QtFfmpegPlayer.exe
```

Run it:

```powershell
.\scripts\run-windows.ps1
```

If PowerShell blocks scripts, run this once in the project directory:

```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass
```

Then run the build command again.

## Manual Windows Build

```powershell
vcpkg install ffmpeg:x64-windows
cmake -S . -B build -G "Ninja" `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_TOOLCHAIN_FILE=C:/dev/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.7.3/msvc2022_64
cmake --build build
cmake --install build --prefix dist/QsPlayer
C:/Qt/6.7.3/msvc2022_64/bin/windeployqt.exe --release --multimedia dist/QsPlayer/bin/QtFfmpegPlayer.exe
```

Copy these FFmpeg DLLs from `C:\dev\vcpkg\installed\x64-windows\bin` to `dist\QsPlayer\bin` if they are not already copied:

- `avcodec-*.dll`
- `avformat-*.dll`
- `avutil-*.dll`
- `swresample-*.dll`
- `swscale-*.dll`

## Linux

```bash
sudo apt install cmake g++ qt6-base-dev qt6-multimedia-dev \
  libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev
cmake -S . -B build
cmake --build build
```

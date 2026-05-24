# Qt + FFmpeg Player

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

## Build

### Windows with vcpkg

```powershell
vcpkg install ffmpeg:x64-windows
cmake -S . -B build -G "Ninja" `
  -DCMAKE_TOOLCHAIN_FILE=C:/path/to/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DCMAKE_PREFIX_PATH=C:/path/to/Qt/6.x.x/msvc2022_64
cmake --build build
```

### Linux

```bash
sudo apt install cmake g++ qt6-base-dev qt6-multimedia-dev \
  libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev
cmake -S . -B build
cmake --build build
```

## Run

```bash
./build/QtFfmpegPlayer
```

On Windows, run:

```powershell
.\build\QtFfmpegPlayer.exe
```

If Windows cannot find FFmpeg or Qt DLLs at runtime, add their `bin` directories to `PATH`, or run the executable from a Qt Developer Command Prompt.

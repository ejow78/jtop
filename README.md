# jtop

A real-time terminal system and process monitor (CPU, RAM, Disk, and Network) for Windows, written in **C++20** using **FTXUI** and the native **Win32 API**.

## Requirements

- Windows 10 / 11
- CMake ≥ 3.20
- MSVC (Visual Studio 2022 Build Tools) with C++20 support

## Build & Run

```powershell
cmake -B build
cmake --build build --config Release
.\build\Release\jtop.exe
```

# jtop

A real-time terminal system and process monitor for Windows, written in **C++20** with **FTXUI** and the native **Win32 API**.

## Features

- **Compute & Memory:** Live global CPU usage (`GetSystemTimes`), logical core count, physical RAM usage (`GlobalMemoryStatusEx`), and system uptime.
- **Disk & Network:**
  - Real-time physical disk read/write throughput via PDH (`\PhysicalDisk(_Total)`).
  - Fixed drive capacity meters (`C:\`, etc.).
  - Real-time network RX/TX throughput across active hardware interfaces (`GetIfTable2`).
- **Interactive Process Table:**
  - Per-process PID, name, CPU %, working-set memory, Disk I/O rate, and thread count.
  - Dynamic sorting by CPU, Memory, Disk I/O, PID, or Name (ascending/descending).
  - Instant case-insensitive filtering by process name or PID.
  - Process termination with a confirmation modal and permission error reporting.
- **Configurable Refresh:** Non-blocking background sampling (`std::jthread`) with live pause/resume and adjustable refresh interval (`250ms` – `5000ms`).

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

## Run Unit Tests

```powershell
ctest --test-dir build -C Release --output-on-failure
```

## Keybindings

| Key | Action |
| :--- | :--- |
| `↑` / `↓` or `k` / `j` | Move selection up / down |
| `PageUp` / `PageDown` | Scroll by 10 rows |
| `Home` / `End` | Jump to top / bottom |
| `/` | Filter processes by name or PID (`Enter` to apply, `Esc` to clear) |
| `c` / `m` / `d` / `p` / `n` | Sort by CPU / Memory / Disk I/O / PID / Name |
| `r` | Reverse sort direction |
| `x` / `Del` / `F9` | Terminate selected process (opens confirmation modal) |
| `Space` | Pause / Resume live updates |
| `+` / `-` | Increase / Decrease refresh interval (`250ms` step) |
| `q` / `Esc` | Quit `jtop` |

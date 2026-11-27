# jtop

Monitor de procesos y recursos del sistema (CPU, RAM, Disco y Red) en terminal (TUI) para Windows, escrito en **C++20** con **FTXUI** y la **API nativa de Win32**.

## Requisitos

- Windows 10 / 11
- CMake ≥ 3.20
- MSVC (Visual Studio 2022 Build Tools) con soporte C++20

## Compilación

```powershell
cmake -B build
cmake --build build --config Release
.\build\Release\jtop.exe
```

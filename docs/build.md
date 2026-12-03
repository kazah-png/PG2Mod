# Build

PG2Mod builds with the Microsoft C++ toolchain (MSVC) on x64 Windows. Everything is
single-file per tool, so both CMake and direct `cl` invocation work.

## Requirements

- Windows 10/11, x64
- Visual Studio 2022 Build Tools (MSVC + Windows SDK)
- CMake 3.20+ (optional; the `cl` route also works)

## Option A — CMake (recommended)

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Outputs are written to `build/Release/`:

| Binary | Kind | Notes |
|--------|------|-------|
| `PG2Mod.exe` | External launcher | locates/launches the game, loads a module |
| `pg2hack.dll` | Internal module | IL2CPP class walker (field offsets) |
| `pg2sdk.dll` | Internal module | IL2CPP SDK dump (typed fields + sizes) |
| `pg2sdk_reflect.dll` | Internal module | reflective-load entry (Win32, no CRT) |
| `pg2dbg.dll` / `pg2mark.dll` | Internal module | injection diagnostics |
| `pg2read.exe` | External probe | memory-access check |
| `pg2scan.exe` | External scanner | runtime structure scan |
| `pg2meta.exe` | External probe | CodeRegistration dump |
| `pg2live.exe` | External scanner | live camera view matrix |
| `pg2move.exe` | External scanner | read-only movement diff |
| `pg2probe.exe` | External probe | object-walk probe |
| `pg2walk.exe` | External walk | object walk (domain→assemblies→images) |
| `pebytes.exe` | External tool | PE byte reader |
| `offsetprobe` | Tool | v39 struct offset probe |

## Option B — direct `cl`

```bat
call "D:\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

:: launcher
cl /nologo /O2 /MT /EHsc /W3 src/launcher/PG2Mod.cpp /Fe:PG2Mod.exe /link user32.lib advapi32.lib
:: internal modules
cl /nologo /O2 /MT /EHsc /W3 /LD src/module/pg2hack.cpp /Fe:pg2hack.dll /link advapi32.lib
cl /nologo /O2 /MT /EHsc /W3 /LD src/module/pg2sdk.cpp  /Fe:pg2sdk.dll  /link advapi32.lib
cl /nologo /O2 /MT /EHsc /W3 /LD src/module/pg2sdk_reflect.cpp /Fe:pg2sdk_reflect.dll /link advapi32.lib user32.lib
cl /nologo /O2 /MT /EHsc /W3 /LD src/module/pg2dbg.cpp /Fe:pg2dbg.dll /link advapi32.lib
cl /nologo /O2 /MT /EHsc /W3 /LD src/module/pg2mark.cpp /Fe:pg2mark.dll /link advapi32.lib
:: external tools
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2read.cpp /Fe:pg2read.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2scan.cpp /Fe:pg2scan.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2meta.cpp /Fe:pg2meta.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2live.cpp /Fe:pg2live.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2move.cpp /Fe:pg2move.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2probe.cpp /Fe:pg2probe.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2walk.cpp /Fe:pg2walk.exe /link psapi.lib
cl /nologo /TC /O2 src/tools/pebytes.c /Fe:pebytes.exe
:: offset probe (compiles against the generated v39 core header)
cl /nologo /O2 /std:c++17 src/sdk/offsetprobe.cpp /Fe:offsetprobe.exe
```

> Note: include `<cstdint>` whenever `uint64_t` is used — the Windows headers do not
> pull it in automatically.

## Running

The probe tools are standalone and **read-only**: start the target process, then run
`pg2read.exe` first to confirm `ReadProcessMemory` access, then the scanners. The
launcher (`PG2Mod.exe`) locates the game and loads an internal module into it.

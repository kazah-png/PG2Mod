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
| `PG2Mod.exe` | External launcher | loads `pg2hack.dll` |
| `pg2hack.dll` | Internal module | IL2CPP class walker (field offsets) |
| `pg2sdk.dll` | Internal module | IL2CPP SDK dump (typed fields + sizes) |
| `pg2read.exe` | External probe | memory-access check |
| `pg2scan.exe` | External scanner | runtime structure scan |
| `pg2meta.exe` | External probe | CodeRegistration dump |

## Option B — direct `cl`

```bat
call "D:\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

cl /nologo /O2 /MT /EHsc /W3 src/launcher/PG2Mod.cpp /Fe:PG2Mod.exe /link user32.lib advapi32.lib
cl /nologo /O2 /MT /EHsc /W3 /LD src/module/pg2hack.cpp /Fe:pg2hack.dll /link advapi32.lib
cl /nologo /O2 /MT /EHsc /W3 /LD src/module/pg2sdk.cpp  /Fe:pg2sdk.dll  /link advapi32.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2read.cpp /Fe:pg2read.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2scan.cpp /Fe:pg2scan.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 src/tools/pg2meta.cpp /Fe:pg2meta.exe /link psapi.lib
```

> Note: include `<cstdint>` whenever `uint64_t` is used — the Windows headers do not
> pull it in automatically.

## Running

1. Place `PG2Mod.exe` and `pg2hack.dll` in the same folder.
2. Start the game.
3. Run `PG2Mod.exe` as Administrator.

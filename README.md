# PG2Mod

A runtime toolchain for the game **Pixel Gun 2** (Unity IL2CPP, Steam). PG2Mod is an
external launcher plus an IL2CPP-aware internal module, built around the fact that the
game exposes no exported IL2CPP API and validates gameplay server-side.

> **Status: in development.** This is a research/engineering project. See `DISCLAIMER.md`.

The repository stays **private** until the toolchain reaches a working state for the
features it targets. Once it is functional, maintainers can flip it to public.

---

## Repository layout

```
.
├── PG2Mod.cpp        # external launcher (locates/launches game, loads module)
├── pg2hack.cpp       # internal IL2CPP module (API resolver + class walker)
├── pg2read.cpp       # external memory-access probe
├── pg2scan.cpp       # external runtime-structure scanner
├── pg2meta.cpp       # external IL2CPP CodeRegistration probe
├── CONTRIBUTING.md
├── CHANGELOG.md
├── SECURITY.md
├── CODE_OF_CONDUCT.md
├── DISCLAIMER.md
└── LICENSE            # MIT
```

## Overview

PG2Mod is split into small, single-purpose tools so each layer can be built and
verified independently:

| Tool | Purpose |
|------|---------|
| `PG2Mod.exe` | Launcher: locates/launches the game, then loads the internal module. |
| `pg2hack.dll` | Internal module. Resolves the IL2CPP API at runtime and walks game classes. |
| `pg2read.exe` | External probe: verifies `ReadProcessMemory` access to the game. |
| `pg2scan.exe` | External scanner: locates runtime structures (projection/view matrices). |
| `pg2meta.exe` | External probe: dumps the IL2CPP `CodeRegistration` / codegen modules. |

## Getting started

### Requirements

- Windows 10/11, x64
- Pixel Gun 2 installed via Steam
- A C++ toolchain (MSVC x64) to rebuild the binaries, or the shipped binaries
- The game's `global-metadata.dat` + `GameAssembly.dll` for IL2CPP analysis

### Build

Each `.cpp` is self-contained and builds with MSVC x64:

```bash
# launcher
cl /nologo /O2 /MT /EHsc /W3 PG2Mod.cpp /Fe:PG2Mod.exe /link user32.lib advapi32.lib
# internal module (dll)
cl /nologo /O2 /MT /EHsc /W3 /LD pg2hack.cpp /Fe:pg2hack.dll /link advapi32.lib
# external probes
cl /nologo /O2 /MT /EHsc /W3 pg2read.cpp /Fe:pg2read.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 pg2scan.cpp /Fe:pg2scan.exe /link psapi.lib
cl /nologo /O2 /MT /EHsc /W3 pg2meta.cpp /Fe:pg2meta.exe /link psapi.lib
```

### Run

1. Place `PG2Mod.exe` and `pg2hack.dll` in the same folder.
2. Start the game.
3. Run `PG2Mod.exe` as Administrator (it attaches to the running game).

## Architecture

Pixel Gun 2 is a **Unity IL2CPP** game. Two facts shape the design:

1. **The IL2CPP API is not exported.** `GameAssembly.dll` exposes no `il2cpp_*`
   exports, so the internal module cannot use `GetProcAddress` to reach the runtime.
   Addresses are recovered by static analysis (see below).
2. **Gameplay is server-authoritative.** The server validates damage/ammo/stats, so the
   cheat surface is limited to client-side information (`ESP`) and aim assistance —
   not damage or economy hacks.

### Recovering the IL2CPP API

`GameAssembly.dll` still contains the full set of `il2cpp_*` function names as a sorted
string table in `.rdata`. Static analysis (Ghidra headless) is used to locate the name
table, its resolver, and the parallel array of function addresses, which yields the
runtime API entry points without relying on exports.

### External tools

Because `ReadProcessMemory` works against the game process, probes (`pg2read`,
`pg2scan`, `pg2meta`) can inspect memory **externally** — no injection, no risk of
crashing the game while hunting structures.

## Reverse-engineering log (build process)

A step-by-step account of how the toolchain was built, so the process is reproducible.

1. **Dumped the game.** Recovered `GameAssembly.dll` + `global-metadata.dat` (metadata
   v39, Unity 6000) and produced class/field layouts with Il2CppDumper.
2. **Checked for an exported API.** Confirmed `GameAssembly.dll` exposes **no**
   `il2cpp_*` exports, which rules out `GetProcAddress`-based runtime access.
3. **Verified external memory access.** Confirmed `ReadProcessMemory` works against the
   game process, which made safe external probes possible (no injection to crash the
   game while hunting structures).
4. **Resolved the loader base.** Noted the preferred ImageBase (`0x180000000`) and
   computed the true runtime addresses of the IL2CPP `CodeRegistration` and
   `MetadataRegistration` from the dumped RVAs (they are absolute in the preferred base,
   not relative to the ASLR-loaded image).
5. **Located the class metadata.** Parsed `CodeRegistration` (`u32 count` + pointer pairs)
   to reach the codegen-module list.
6. **Found the API symbol table.** `GameAssembly.dll` `.rdata` contains the full sorted
   `il2cpp_*` name table (no per-string pointers), so the resolver uses a base pointer +
   index into a parallel function-address array.
7. **Recovering API addresses.** Headless static analysis is used to locate the resolver
   and the parallel address array, yielding the runtime API entry points.
8. **Calibration anchors.** External scans identified stable runtime structures (e.g. the
   camera projection matrix) to anchor pointer chains while investigating.

## Notes on offsets

- IL2CPP class/field offsets are recovered with [Il2CppDumper]
  (https://github.com/Perfare/Il2CppDumper).
- Offsets are build-specific; after a game update they must be regenerated.

## License

Distributed under the MIT License. See `LICENSE`.

# PG2Mod

A runtime toolchain for **Pixel Gun 2** (Unity IL2CPP, Steam). PG2Mod is an external
launcher plus IL2CPP-aware analysis modules, built around the fact that the game
**exports the IL2CPP introspection API** (`GameAssembly.dll`, 241 `il2cpp_*`
functions) and validates gameplay server-side.

> **Status: research / engineering project.** See `DISCLAIMER.md`. The repository is
> public; it is maintained as an interoperability and reverse-engineering study of the
> operator's own game files.

---

## Repository layout

```
.
├── CMakeLists.txt
├── src/
│   ├── launcher/PG2Mod.cpp      # external launcher (locate/launch + load module)
│   ├── module/
│   │   ├── pg2hack.cpp          # IL2CPP class walker (class/field offsets)
│   │   ├── pg2sdk.cpp           # IL2CPP SDK dumper (typed fields + sizes)
│   │   ├── pg2sdk_reflect.cpp   # reflective-load entry (Win32-only, no CRT)
│   │   ├── pg2dbg.cpp           # step-traced diagnostic dumper
│   │   └── pg2mark.cpp          # minimal DllMain marker (injection test)
│   ├── tools/
│   │   ├── pg2read.cpp          # external memory-access probe
│   │   ├── pg2scan.cpp          # runtime structure scanner
│   │   ├── pg2meta.cpp          # CodeRegistration/codegen probe
│   │   ├── pg2live.cpp          # live camera view-matrix scanner
│   │   ├── pg2move.cpp          # read-only movement diff
│   │   ├── pg2probe.cpp         # object-walk probe
│   │   ├── pg2walk.cpp          # external object walk (domain→assemblies→images)
│   │   └── pebytes.c            # PE byte reader at an RVA
│   └── sdk/offsetprobe.cpp      # v39 il2cpp struct offset probe
├── scripts/ghidra/il2cpp_find.py # headless helper for API-address recovery
├── docs/
│   ├── build.md
│   └── reverse-engineering-log.md
├── .github/ (issue/PR templates)
├── CONTRIBUTING.md · CHANGELOG.md · SECURITY.md · CODE_OF_CONDUCT.md
├── DISCLAIMER.md
└── LICENSE            # MIT
```

## Overview

PG2Mod is split into small, single-purpose tools so each layer can be built and
verified independently:

| Tool | Purpose |
|------|---------|
| `PG2Mod.exe` | External launcher: locates/launches the game and loads the internal module. |
| `pg2hack.dll` | Internal module: resolves the IL2CPP API and walks game classes (field offsets). |
| `pg2sdk.dll` | Internal module: walks classes and records field type + offset + class size. |
| `pg2sdk_reflect.dll` | Reflective-load entry payload (Win32 I/O only, no CRT). |
| `pg2dbg.dll` / `pg2mark.dll` | Injection diagnostics (step trace / DllMain marker). |
| `pg2read.exe` | External probe: verifies `ReadProcessMemory` access. |
| `pg2scan.exe` | External scanner: runtime structures (projection/view matrices). |
| `pg2meta.exe` | External probe: `CodeRegistration` / codegen modules. |
| `pg2live.exe` | External scanner: live camera view matrix (two-pass). |
| `pg2move.exe` | External scanner: read-only movement diff. |
| `pg2probe.exe` | External object-walk probe. |
| `pg2walk.exe` | External object walk (domain → assemblies → images). |
| `pebytes.exe` | PE byte reader at an RVA. |
| `offsetprobe` | Compiles the v39 core header and prints struct offsets. |

## Getting started

### Requirements

- Windows 10/11, x64
- Pixel Gun 2 installed via Steam
- A C++ toolchain (MSVC x64) to rebuild the binaries
- The game's `global-metadata.dat` + `GameAssembly.dll` for IL2CPP analysis

### Build

Each source file is self-contained and builds with MSVC x64. Both **CMake** and
direct `cl` invoke are supported — see [`docs/build.md`](docs/build.md).

### Run

The probe suite is standalone and **read-only**: start the game and run a tool, e.g.
`pg2read.exe` first to confirm memory access, then the scanners. The launcher
(`PG2Mod.exe`) locates the game and loads an internal module into it.

## Architecture

Pixel Gun 2 is **Unity IL2CPP**. Two facts shape the design:

1. **The IL2CPP API is exported.** `GameAssembly.dll` exposes 241 `il2cpp_*`
   functions, so the runtime introspection set is reachable directly (see below).
2. **Gameplay is server-authoritative.** The server validates damage/ammo/stats, so
   the meaningful analysis surface is client-side *information* — camera and world
   transforms, entities — not damage or economy values.

### Working with the IL2CPP API

The IL2CPP API is **exported** by `GameAssembly.dll`. The internal modules resolve it
with `GetProcAddress` and walk assemblies/images/classes at runtime; the external
tools read process memory with plain `ReadProcessMemory` and recover runtime globals
and offsets by decoding the exported functions from the on-disk image. See
[`docs/reverse-engineering-log.md`](docs/reverse-engineering-log.md) for the
build-specific findings (metadata v39, camera view matrix, v39 SDK, function-body
recovery).

## Notes on offsets

- IL2CPP class/field offsets are recovered with
  [Il2CppDumper](https://github.com/Perfare/Il2CppDumper) and verified with
  `Il2CppInspectorRedux`.
- Offsets are build-specific; after a game update they must be regenerated.

## License

Distributed under the MIT License. See `LICENSE`.

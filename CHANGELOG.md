# Changelog

All notable changes to this project are documented here.
The format is based on [Keep a Changelog](https://keepachangelog.com/) and this project
adheres to semantic-ish versioning.

## [Unreleased]

### Added
- Project scaffolding: `README`, `LICENSE` (MIT), `DISCLAIMER`, `CONTRIBUTING`,
  `SECURITY`, code of conduct, issue/PR templates.
- Source tools:
  - `PG2Mod.cpp` — external launcher that locates/launches the game and loads the
    internal module via `LoadLibrary` injection.
  - `pg2hack.cpp` — internal module; IL2CPP runtime resolver + class walker. With the
    game running it dumps 243 assemblies / 5079 classes with field offsets to
    `C:\pg2\.dlog`.
  - `pg2sdk.cpp` — internal module (v2 SDK dumper); walks every non-engine class and
    records field **type**, field offset, and **class instance size**, producing the
    typed SDK needed for an external ESP/aimbot.
  - `pg2read.cpp` — external probe validating cross-process memory reads.
  - `pg2scan.cpp` — external scanner for runtime structures (projection/view matrices,
    live-matrix two-pass detection).
  - `pg2meta.cpp` — external probe dumping the IL2CPP `CodeRegistration` / codegen
    modules.

### Engineering
- Confirmed the game is IL2CPP (metadata v39, Unity 6000).
- **The IL2CPP runtime API is exported** by `GameAssembly.dll` (241 `il2cpp_*`
  functions). An earlier "zero exports" reading was a bug in a hand-rolled PE export
  parser; resolving via `GetProcAddress` works directly.
- Confirmed `ReadProcessMemory` works against the game process (external tools avoid
  injection).
- Identified the injection fix: **`LoadLibraryA` over manual-mapping** — a manual map
  of a `/MT` CRT module fails C++ runtime init, which caused the earlier crash. With
  correct API signatures plus LoadLibrary injection, the dumper loads and runs cleanly.
- Documented preferred ImageBase (`0x180000000`) handling for `CodeRegistration` /
  `MetadataRegistration` RVA resolution.
- Documented that on-process DLL injection is **blocked** (launcher returns a module
  base but the injected `DllMain` never runs), verified with a minimal marker DLL and
  across privilege/elevation configurations.
- **Pivot to a fully external cheat**: no DLL in the game process; use external
  scanning + static offsets for camera view-matrix and player-entity recovery.

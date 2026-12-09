# Changelog

All notable changes to this project are documented here.
The format is based on [Keep a Changelog](https://keepachangelog.com/).

## [ARCHIVED] — 2026-12-03

Project closed as a **scope experiment**. Last files pushed 2026-12-03 20:07 +0100
(`b851ee8`). Last working build: `pg2esp_ovl29.dll`. Final commit `pg2esp_ovl30`
(unvalidated) reads exact `NetworkTransform._renderPosition`. See README ARCHIVED banner.

## [Unreleased]

### Added
- **Working ESP overlay** (`pg2esp_ovl.cpp`) injected via `LoadLibrary`:
  - Reads enemy positions from the Fusion simulation (`Simulation._metaLookup(+0x168)`
    → `NetworkObjectMeta.Instance(+0xF0)` → `NetworkedBehaviours(+0x70)`).
  - Captures the game's **real world→clip view-projection matrices** and uses them
    directly, scoring by onscreen projection → picks the actual render camera.
  - Per-pixel-alpha layered window (`UpdateLayeredWindow`) over a windowed game.
  - Overlay pinned to the game's client origin (`clientAt` = title-bar offset) so
    drawn boxes map 1:1 to the game surface.
  - SEH-guarded tick loop: page faults log `FAULT` instead of crashing the game.

## [0.0.1] — 2026-12-03

First fully working ESP release (ovl16): enemy boxes render live for the first time.

### Added
- `pg2esp_ovl16.dll` release asset — working ESP overlay (enemy boxes).
- Projection pipeline: real camera view-proj selection with onscreen+spread scoring.

## [0.1.0] — 2026-12-03

### Added
- External launcher: `PG2Mod.cpp` — locates/launches the game and loads an internal
  module (with `LoadLibrary` injection, `SeDebugPrivilege` handling, per-invocation
  module name).
- IL2CPP analysis modules:
  - `pg2hack` — class walker (class/field offsets), walked 243 assemblies /
    5079 classes.
  - `pg2sdk` — typed SDK dump (field type + offset + class size).
  - `pg2sdk_reflect` — reflective-load entry (Win32 I/O only, no CRT).
  - `pg2dbg` — step-traced diagnostic dumper.
  - `pg2mark` — minimal DllMain marker for injection tests.
- External read-only tools:
  - `pg2read` — verifies `ReadProcessMemory` access.
  - `pg2scan` — runtime structure scanner (projection/view matrices).
  - `pg2meta` — `CodeRegistration` / codegen probe (recovered `0x189A70C70` /
    `0x18B859880`).
  - `pg2live` — two-pass scanner for the live camera view matrix.
  - `pg2move` — read-only movement diff.
  - `pg2probe` — object-walk probe.
  - `pg2walk` — external object walk (domain → assemblies → images).
  - `pebytes` — PE byte reader at an RVA.
- `offsetprobe` — `offsetof` probe against the v39 core header.
- `scripts/ghidra/il2cpp_find.py` — headless helper for API-address recovery.
- Project scaffolding: `README`, `LICENSE` (MIT), `DISCLAIMER`, `CONTRIBUTING`,
  `SECURITY`, code of conduct, issue/PR templates.

### Engineering
- Confirmed the target is Unity IL2CPP (metadata v39, Unity 6000) and that
  `GameAssembly.dll` **exports** the `il2cpp_*` introspection API (241 functions).
- Confirmed `ReadProcessMemory` works against the target (~2.6 GB readable),
  enabling read-only external probes.
- Recovered the live camera **view matrix** (row-major, last-row translation) and the
  projection matrix for the world→clip transform.
- Generated the v39 C++ SDK with `Il2CppInspectorRedux`; `CodeRegistration` /
  `MetadataRegistration` match live reads.
- Pinned base il2cpp struct offsets with a compiled `offsetof` probe.
- Recovered runtime globals/offsets by decoding exported API function bodies.

### Notes
- All offsets are build-specific; regenerate after a game update.
- Intended for authorized interoperability and reverse-engineering research on the
  operator's own game files.

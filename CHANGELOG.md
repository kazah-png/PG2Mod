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
    internal module.
  - `pg2hack.cpp` — internal module; IL2CPP runtime resolver + class walker (dump mode).
  - `pg2read.cpp` — external probe validating cross-process memory reads.
  - `pg2scan.cpp` — external scanner for runtime structures (projection/view matrices,
    live-matrix two-pass detection).
  - `pg2meta.cpp` — external probe dumping the IL2CPP `CodeRegistration` / codegen
    modules.

### Engineering
- Confirmed the game is IL2CPP with no exported `il2cpp_*` API.
- Confirmed `ReadProcessMemory` works against the game process (external tools avoid
  injection).
- Documented preferred ImageBase (`0x180000000`) handling for `CodeRegistration` /
  `MetadataRegistration` RVA resolution.
- Identified the sorted `il2cpp_*` name table in `.rdata`.
- In progress: recovering the parallel function-address array via static analysis.

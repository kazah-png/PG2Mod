# Reverse-engineering log

A dated, build-specific account of how the PG2Mod toolchain was produced, so the
process is reproducible. **All offsets below are for one specific game build and go
stale after an update.**

Target: **Pixel Gun 2** (Cubic Games, Steam). Unity IL2CPP, metadata **v39** (Unity 6000).

## 1. Dump

Recovered `GameAssembly.dll` + `global-metadata.dat` and produced class/field layouts
with Il2CppDumper. Verified the dump by re-running it against the same binaries and
confirming identical output.

## 2. No exported IL2CPP API

`GameAssembly.dll` exposes **zero** `il2cpp_*` exports. That rules out
`GetProcAddress`-based access and forces either:

- pattern/signature recovery of the API, or
- external (RPM) reads with statically-recovered offsets.

## 3. External memory reads work

`ReadProcessMemory` succeeds against the game process (`pg2read.exe`). ~1200 readable
committed regions (~2.6 GB). This makes the external probes safe: no injection, no risk
of crashing the game while hunting structures.

## 4. Image base handling

`Il2CppDumper` reports `CodeRegistration` / `MetadataRegistration` as **absolute
addresses against the preferred ImageBase** (`0x180000000`), not as RVAs from the
ASLR-loaded image. The real runtime addresses are:

```
CodeRegistration     = GameAssembly.base + (0x189A70C70 - 0x180000000)
MetadataRegistration = GameAssembly.base + (0x18B859880 - 0x180000000)
```

## 5. CodeRegistration layout

Parsed as an array of `u32 count` + pointer entries (stride 16). The codegen-module
list is reached from the last valid entry.

## 6. The API symbol table

`.rdata` holds the full **sorted** `il2cpp_*` name table. There are no per-string data
pointers — the resolver uses a base pointer into the blob plus an index into a parallel
array of function addresses. Recovering that parallel array is the current step.

## 7. Recovering API addresses

Headless static analysis (Ghidra) is used to locate:

- the resolver that indexes the name blob, and
- the parallel function-address array.

This yields the runtime API entry points (`il2cpp_class_get_fields`,
`il2cpp_class_from_name`, `il2cpp_domain_get_assemblies`, etc.) without needing exports.

## 8. Calibration anchors

External scans (`pg2scan.exe`) verified stable runtime structures, e.g. the camera
**projection matrix** (focal `m[0]`, `m[5]`; `m[11] == -1.0`). A two-pass scan was
used to try to isolate the live view matrix (matrices that change between two
snapshots) from static/baked ones.

## Notes

- The game is **server-authoritative** for combat/economy values, so the viable cheat
  surface is client-side information (ESP) and aim assistance — not damage or economy
  hacks.
- Everything here is build-specific; regenerate after a game update.

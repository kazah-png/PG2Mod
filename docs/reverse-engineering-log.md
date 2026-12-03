# Reverse-engineering log

A dated, build-specific account of how the PG2Mod toolchain was produced, so the
process is reproducible. **All offsets below are for one specific game build and go
stale after an update.**

Target: **Pixel Gun 2** (Cubic Games, Steam). Unity IL2CPP, metadata **v39** (Unity 6000).

## 1. Dump

Recovered `GameAssembly.dll` + `global-metadata.dat` and produced class/field layouts
with Il2CppDumper. Verified the dump by re-running it against the same binaries and
confirming identical output.

## 2. The IL2CPP API is exported

`GameAssembly.dll` **does** export the IL2CPP runtime API — 241 `il2cpp_*` functions,
including `il2cpp_domain_get_assemblies`, `il2cpp_assembly_get_image`,
`il2cpp_image_get_class_count`, `il2cpp_image_get_class`, `il2cpp_class_get_fields`,
`il2cpp_field_get_offset`, `il2cpp_field_get_type`, `il2cpp_type_get_name`, and
`il2cpp_class_get_instance_size`. An earlier "zero exports" reading was a bug in a
hand-rolled PE export parser, not the reality of the binary. Resolving via
`GetProcAddress` works directly.

## 3. External memory reads work

`ReadProcessMemory` succeeds against the game process (`pg2read.exe`). ~1200 readable
committed regions (~2.6 GB). This makes external probes safe: no injection, no risk of
crashing the game while hunting structures.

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
list is reached from the last valid entry. A first read can return garbage while the
target is still settling; a second read at the same address yields valid pointers —
retry-on-partial is required.

## 6. Runtime dumper (working) — `pg2hack.cpp`

A LoadLibrary-injectable module resolves the API with `GetProcAddress` and walks every
assembly/image/class, writing class names, namespaces and field offsets to
`C:\pg2\.dlog`. Injection uses **LoadLibraryA** (not manual-mapping): a manual map of a
`/MT` CRT module fails to initialize C++ runtime state, which was the real cause of the
earlier crash. With the correct API signatures plus LoadLibrary injection the module
loads cleanly and dumps **243 assemblies / 5079 classes** (~1.2 MB of class+field data).

## 7. SDK dumper (next) — `pg2sdk.cpp`

Same injection mechanism, richer output: every non-engine class with **field type**
(`il2cpp_field_get_type` + `il2cpp_type_get_name`), field offset, and **class instance
size** (`il2cpp_class_get_instance_size`). This produces the structured SDK (structs for
the player/transform/health/team/camera objects) needed to assemble an external
ESP/aimbot against typed offsets instead of guessed ones.

## 8. Calibration anchors

External scans (`pg2scan.exe`) verified stable runtime structures, e.g. the camera
**projection matrix** (focal `m[0]`, `m[5]`; `m[11] == -1.0`). A two-pass scan was used
to try to isolate the live view matrix (matrices that change between two snapshots)
from static/baked ones; with the type information from §7 the true view matrix can be
identified precisely.

## 8b. Live camera view matrix recovered (external)

A two-pass scan (`pg2live`) reliably recovers the live camera **view matrix** in a
game session by matching an orthonormal 3×3 rotation block together with a
translation row that changes when the camera moves. Layout confirmed:

- **Row-major**; rotation in the upper-left 3×3; last row = `(-camX, -camY, -camZ, 1)`.
- Each session it re-locates the matrix by scan, so the external cheat does not rely
  on frozen offsets.
- Combines with the already-found **projection** matrix (perspective, `m[11] == -1`,
  focal `m[0]`/`m[5]`) to produce the world→clip transform required by the ESP.

Example live view (one of several Unity camera copies, clean rotation):

```
camPos=(1.2, -2.3, -44.3)
-0.8748  0.0039 -0.4844  0.0000
-0.0052  0.9998  0.0175  0.0000
 0.4844  0.0178 -0.8747  0.0000
-1.1825  2.2900 44.2795  1.0000
```

## 8c. Entity-list brute force is not viable

A two-pass movement scanner was built to find live player `Vector3`s by diffing
whole writable memory. In practice it collected **~717M candidates**: near-zero / low
magnitude floats exist throughout the heap, so no range filter isolates player
positions, and the cluster dedupe became O(n²) (the run hung at ~10 GB).

**Result:** a full-memory movement scan cannot cleanly separate players on this
build. Finding the entity list in clean form requires either (a) re-entering the
process (blocked, see §9), or (b) walking the IL2CPP object graph externally from
metadata-derived static offsets, which is the remaining heavy path.

The camera view matrix (§8b) and projection remain the solid, anchored foundation
for the world→screen transform.

## 8d. Camino 1 foundation: v39 SDK generated

The modern IL2CPP layout (metadata v39 / Unity 6000) was recovered with
Il2CppInspectorRedux against the current binaries. C++ scaffolding was generated
(the game's full struct/field layout + the base `Il2CppClass`/`Il2CppImage`/
`Il2CppDomain` offsets + metadata/CodeReg addresses). It corroborates the live probes:

```
CodeRegistration     = 0x189A70C70   (matches earlier live read)
MetadataRegistration = 0x18B859880   (matches earlier live read)
```

**Note on Unity 6000 layouts:** the modern `Il2CppImage` carries `typeCount` and a
`nameToClassHashTable` instead of a plain `classes` array, so external class
enumeration has to go through the type hash table rather than a direct array.
Finding a named class + its static singleton remains the heavy step, but the exact
struct offsets are now pinned (deterministic) instead of guessed.

## 9. On-process DLL loading is blocked

A series of controlled injections (via `LoadLibraryA` from the launcher) were tried
against running game processes. The launcher reports a non-zero module base (looks
like success), but the injected module's `DllMain` **never runs** — a minimal marker
DLL that writes a file from `DllMain` produces no file, across several distinct
processes and after verifying the privilege path (`SeDebugPrivilege`, matching
elevation: elevated launcher attaching to a non-elevated game). One early run did
produce a class dump, which indicates the block is not uniform, but the current state
of the game process rejects load-time entry. This strongly implies the runtime denies
foreign library injection even though it still permits read access.

**Consequence / decision:** stop depending on in-process entry. The read side is
confirmed working (`ReadProcessMemory` succeeds; ~1200 readable regions), so the
project pivots to a **fully external** cheat: recover the camera view matrix and the
player entity list by external scanning + static offsets, with no DLL in the game
process.

## Notes

- The game is **server-authoritative** for combat/economy values, so the viable cheat
  surface is client-side information (ESP) and aim assistance — not damage or economy
  hacks.
- Everything here is build-specific; regenerate after a game update.

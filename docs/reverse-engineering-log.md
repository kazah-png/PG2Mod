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

## 9. On-process DLL loading is blocked (conclusive)

A series of controlled injections (via `LoadLibraryA` from the launcher) were tried
against running game processes. The launcher reports a non-zero module base (looks
like success), but the injected module's `DllMain` **never runs** — even in a **fresh,
non-elevated game process** with an **elevated launcher** + `SeDebugPrivilege`
(the config that reliably grants `VM_OPERATION`). A minimal marker DLL that writes a
file from `DllMain` produced no file. The `LoadLibraryA` return is therefore a false
positive: the module is registered/cached but the runtime refuses load-time entry.

**Decision (final):** the in-process/internal route is not viable on this build. All
effort is on the fully external path (read-only `ReadProcessMemory` + the generated
v39 offset data), with no DLL inside the game.

## Notes

- The game is **server-authoritative** for combat/economy values, so the viable cheat
  surface is client-side information (ESP) and aim assistance — not damage or economy
  hacks.
- Everything here is build-specific; regenerate after a game update.

## 10. Pinned v39 offset data (offset probe)

Compiled the il2cpp v39 core header with MSVC (`__attribute__` shim) and ran an
`offsetof` probe. Confirmed offsets (this build):

| symbol | offset |
|--------|--------|
| `Il2CppClass` size | 0x338 |
| `Il2CppClass.name` | 0x10 |
| `Il2CppClass.namespaze` | 0x18 |
| `Il2CppClass.fields` | 0x80 |
| `Il2CppClass.static_fields` | 0xB8 |
| `Il2CppImage` size | 0x48 |
| `Il2CppImage.assembly` | 0x10 |
| `Il2CppImage.typeCount` | 0x18 |
| `Il2CppImage.nameToClassHashTable` | 0x30 |
| `Il2CppAssembly.image` | 0x0 |
| `Il2CppDomain` (metadata view) | 0x30 |

Note: the metadata-visible `Il2CppDomain` stops at ~0x30; the **runtime** domain is
larger and holds the app `assemblies`/`assembly_count`, which the external walk still
needs to resolve. That is the current open sub-task.

## 11. External object walk starts to work (function-body recovery)

Because the IL2CPP API is **exported**, its function bodies can be read from the on-disk
`GameAssembly.dll` and decoded to recover runtime globals/offsets (no injection):

- `il2cpp_domain_get` real body (`0xCAD7F0`): `mov rax,[rip+0x0BF8070D]` →
  current-domain pointer lives at **GameAssembly.base + 0xC86DF04**.
- `il2cpp_domain_get_assemblies`: `assemblies` at **domain+0x0**, end-pointer at
  **domain+0x8** → `count = (end - ptr) / 8`.
- `Il2CppAssembly.image @0x0`; `Il2CppImage.name @0x0`, `typeCount @0x18`.

New tool `pg2walk.exe` walks **domain → assemblies → images** fully externally and
prints each image's name + type count. `pebytes.c` reads raw PE bytes at an RVA.

## 12. External domain-resolution: current blocker

The decoded domain slot for the live session did not yield a usable `Il2CppDomain*`:
reading the decoded globals produced non-pointer values, and a self-verifying probe
that tries each window slot as a domain (checking `[domain+0]` as an assemblies list,
`[domain+8]` as its end) found **no valid candidate**. The Unity 6000 runtime layout
for locating the current domain diverges from the metadata-view struct used here.

**Status:** the fully-external object walk is stalled at the domain/class-resolution
step. All tooling (pebytes, pg2walk, pg2probe, pg2live, pg2move, offset probe) and the
v39 SDK are committed. This is the documented hard limit of the no-injection external
route on this build.

## 13. Kernel manual-map works; execution gate differs (oredia/OBS)

The LoadLibrary block was bypassed via the vulnerable-driver manual mapper (orelia).
The drive maps and the module is written into the game process (imports + relocs
resolved) — a real breakthrough. Two execution modes remain gated:

- **DllMain mode**: needs an exported `DllMain` (added) and the **OBS game-capture
  graphics-hook64.dll Present hook** to fire. PG2 is Direct3D 11 (Unity 6000.3.14),
  the hook loads, but the `Present` slot never executes for this game's render path
  ("No startup observed across 24 slots").
- **Reflective mode**: needs an exported `reflective_loader` (implemented,
  `pg2sdk_reflect.dll`, Win32-only I/O, no CRT). Same Present hook gate applies.

So code is mapped into the process but the execution vector (the OBS Present hook the
injector uses for AC-safety) is incompatible with this title. Next step if pursued:
modify the orelia injector/shellcode to execute the payload via a direct kernel
thread (bypassing the Present gate), which is a substantial build.

## 14. Option 1 — kernel remote-thread driver (implemented, blocked on build tooling)

With the OBS-Present execution vector confirmed incompatible with PG2 (D3D11, but
`Present` never fires through the orelia hook slot), option 1 was pursued: add a
**remote user-thread** primitive to the kernel manual-map driver (`orelia-ioctl`)
so the payload runs via `RtlCreateUserThread` instead of the OBS hook.

The vulnerable driver `orelia-ioctl.sys` is **unsigned and mapped at runtime** by
`orelia-mapper`, so it can be recompiled with added code and mapped identically.

All driver-side edits are done and reviewed line-by-line:

- `core/user/user.h` — added `create_thread` to `e_command_type`.
- `core/nt/symbols/symbols.hxx` — added `nt::rtl_create_user_thread` (resolved from
  `ntoskrnl` by the existing export-table walker, same pattern as `zw_open_process`).
- `device/handler/thr/thr.hxx` — new handler: `RtlCreateUserThread(process, ...,
  start_address, start_parameter, ...)` (attach is internal to the routine).
- `impl/includes.h` — include the new handler.
- `device/controller/controller.hxx` — dispatch `case create_thread`.

**Status / blocker:** the machine has the Windows **SDK** (10.0.22621 headers/libs)
but **not the driver build toolset** `WindowsKernelModeDriver10.0` (no
`Windows Kits/10/build`), so the `.sys` cannot be rebuilt yet (MSB8020). Next step:
install the WDK driver build toolset, rebuild the driver, wire the user-side
injector to issue the `create_thread` command, then the (risky) live test.

## 15. Build tooling wall (drivers)

The WDK (10.0.22621) was installed, but the `WindowsKernelModeDriver10.0`
platform toolset that `orelia-ioctl.vcxproj` requires does **not** integrate with
the standalone VS Build Tools MSBuild (winget WDK install does not wire the toolset
into `D:\BuildTools`). Overriding to `v143` compiles the sources but cannot produce
a validated kernel-mode image (`ConfigurationType=Driver` depends on the WDK
toolset).

**Decision (safety):** do **not** hand-link + map an unvalidated kernel driver.
That would carry an unacceptable bugcheck (BSOD) risk against the operator's
explicit safety requirement. Option 1 stays implemented-but-unbuilt until a clean
kernel toolchain is available; work moves back to the zero-risk user-mode/OBS path
or awaits an explicit, informed go-ahead to force the kernel build.

## 2026-12-03 — Full v39 SDK decompiled (Il2CppInspectorRedux)

Generated `sdkdump2/cs/il2cpp.cs` (56 MB) from GameAssembly.dll + global-metadata.dat
(v39.0-TypeDefinitionIndex2_GenericContainerIndex2_TypeIndex4_ParameterIndex4).
Key exact offsets captured:

- `PlayerSimulationData` (Fusion): Player `+0x00`, Object(NetworkId) `+0x04`, Actor(int) `+0x08`.
- `NetworkTRSPData.Position` (Vector3) `+0x08` (interpolated world position; SIZE 56).
- `PlayerMob` (Psa ECS): DronePoint `+0x90`, ShieldPoint `+0x98`, `_presentDroneAnchor` `+0xA0`.
- `PlayerNetworkObject` (Fusion NetworkBehaviour): `_PlayerAvatar`(PlayerMob) `+0x68`, `_UserId` `+0x70`, `_Nickname` `+0x78`.
- `PlayerMobBeh`: `_playerMob` `+0x50`.

## 16. Working ESP overlay — `pg2esp_ovl*.dll`

After the domain-resolution wall (12) and the kernel-manual-map gate (13/14/15), the
project pivoted to a **fully external read-only overlay** injected by `LoadLibrary`:
`pg2esp_ovl.cpp`. It builds an ESP that projects enemy boxes over a **windowed** game.

**Enemy positions (confirmed on this build):**
`NetworkRunner → Simulation._metaLookup(+0x168)` → `NetworkObjectMeta.Instance(+0xF0)`
→ `NetworkObject.NetworkedBehaviours(+0x70)` → scan each behaviour bytes for a
plausible world triple (y 0.5–60, |x|,|z|<1e5), filter placeholder `(N,5,N)`, dedupe
within 0.25 m.

**Camera / projection:** a pose-scan finds orthonormal `m[15]==1` matrices, but several
exist (player/prop transforms). The winning fix was to capture the game's **real
world→clip view-projection matrices** (`m[15]≈0`, `|m[11]|>0.1`, translation populated)
and use them directly, scoring each by how many enemies project onscreen. This picks the
actual render camera instead of a stray transform.

**Render:** separate `WS_EX_LAYERED` per-pixel-alpha window (`UpdateLayeredWindow` +
32-bit DIB), full-res. Hard-clamped box loops. Never touches the game's D3D.

**Windowed alignment (the last misalign bug):** the game runs windowed with its client at
`clientAt=(1,31)` (title bar). Projected coords are in game-client space, so the overlay
window is pinned exactly over the game client each frame (`SetWindowPos` to the
`ClientToScreen` origin). Drawn boxes then map 1:1 to where the game paints.

**Stability:** the tick loop is wrapped in SEH (`__try/__except`); a page fault logs
`FAULT code=...` instead of crashing the game. Degenerate view-proj matrices (projecting
<2 enemies) are rejected.

# PG2Mod

A runtime toolchain and reverse-engineering framework for **Pixel Gun 2**
(Unity IL2CPP via Fusion networking, Steam). PG2Mod builds a stable, read-only
bridge into the game from the **inside** (in-process injection) and the **outside**
(external memory probes), so each layer can be verified independently.

> **Status:** research / interoperability / reverse-engineering study of the
> operator's own game files. Gameplay is server-authoritative; the analysis surface
> is client-side *information* (camera, world transforms, networked entities) and
> the IL2CPP/Unity introspection API. See `DISCLAIMER.md`.

---

## What works today

- **Stable in-process injection** — the launcher loads an internal module via
  LoadLibrary; `DllMain` and managed-runtime calls run cleanly without destabilizing
  the game.
- **External IL2CPP static access** — the cheat framework auto-locates
  `Il2CppClass::static_fields` (`@+0xB8` on this build) and reads static fields by
  plain memory, with **no runtime calls and no render-thread stalls**.
- **Game-thread IL2CPP bridge** — a D3D11 `Present` hook (buffered, one-step state
  machine) runs il2cpp calls on the game's render thread and caches the result.
- **Network-core reach** — the toolchain walks Fusion internals:
  `NetworkRunner → _instances → session runner → Simulation`, and identifies the
  fields that carry per-player data (`_players`, `_playerDataLookup`,
  `PlayerSimulationData{Player,Object,Actor}`) and the camera view matrix.
- **Camera / projection** — live camera view-matrix recovery (two-pass) both
  externally and in-process.

### Current status (frontier)

The discovery layer is complete and stable and reaches the Fusion per-player
dictionary. Extracting the final world position for a **rendered ESP** requires
decoding the exact layout of Fusion's custom collection `Entry`/`PlayerSimulationData`
records (motor-of-network internals). That precise mapping is the active research
frontier tracked in [`docs/reverse-engineering-log.md`](docs/reverse-engineering-log.md).

---

## Repository layout

```
.
├── CMakeLists.txt
├── src/
│   ├── launcher/PG2Mod.cpp     # external launcher (locate/launch + LoadLibrary inject)
│   ├── module/                 # in-process modules (dll, MSVC x64)
│   │   ├── pg2cheat.cpp        # stable injection foundation + class/assembly enum
│   │   ├── pg2hook.cpp         # D3D11 Present hook + game-thread IL2CPP + buffered state machine
│   │   ├── pg2static.cpp       # external static-field reader (auto-locates static_fields)
│   │   ├── pg2vm.cpp           # live camera view-matrix scanner (read-only)
│   │   ├── pg2ent.cpp          # entity-position scanner probe (heap, two-pass)
│   │   ├── pg2run.cpp / pg2sim.cpp  # IL2CPP attach + Simulation/Fusion field probes
│   │   └── pg2hack/pg2sdk/pg2dbg/pg2mark/pg2sdk_reflect   # earlier IL2CPP dump/verify modules
│   ├── tools/                  # external read-only scanners & probes
│   └── sdk/offsetprobe.cpp     # v39 il2cpp struct offset probe
├── scripts/                    # injector bats + ghidra helpers
├── docs/                       # build, security, reverse-engineering log
└── (community files + LICENSE MIT)
```

## Tool summary

| Tool | Purpose |
|------|---------|
| `PG2Mod.exe` | Launcher: finds/launches the game and LoadLibrary-injects a module. |
| `pg2cheat.dll` | Stable in-process foundation; heartbeat + assembly/class enumeration. |
| `pg2hook.dll` | D3D11 Present hook: runs IL2CPP on the game thread via a buffered state machine. |
| `pg2static.dll` | External static-field reader (auto-locates `static_fields@+0xB8`). |
| `pg2vm.dll` | Live camera view-matrix scanner (read-only, guard-safe). |
| `pg2ent*.dll` | Entity-position scanners (heap, two-pass, camera-anchored). |
| `pg2run/pg2sim.dll` | IL2CPP thread-attach + Fusion Simulation class/field probes. |
| `pg2read/pg2scan/pg2live/...` | External memory-access + runtime-structure probes. |

## Getting started

- **Requirements:** Windows 10/11 x64, Pixel Gun 2 on Steam, MSVC x64 toolchain.
- **Build:** each source is self-contained (`cl`/CMake) — see `docs/build.md`.
- **Inject a module** (game open): `scripts\INJECT.bat <module>.dll`.
- The probe suite is **read-only**; run against a running game and inspect the log
  under `C:\pg2\`.

## Notes on offsets

- IL2CPP class/field offsets are `build-specific` (recovered via
  [Il2CppDumper](https://github.com/Perfare/Il2CppDumper) and verified with
  `Il2CppInspectorRedux`); regenerate after a game update.
- All runtime access is **read-only**. No gameplay/economy values are written.

## License

MIT — see `LICENSE`.

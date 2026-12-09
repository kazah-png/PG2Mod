# PG2Mod

A runtime toolchain and reverse-engineering framework for **Pixel Gun 2**
(Unity IL2CPP via Fusion networking, Steam). PG2Mod builds a stable, read-only
bridge into the game from the **inside** (in-process injection) and the **outside**
(external memory probes), so each layer can be verified independently.

> **Status:** research / interoperability / reverse-engineering study of the
> operator's own game files, delivered as an **external, read-only** ESP overlay.
> Gameplay is server-authoritative; the tool reports client-side *information*
> (camera, world transforms, networked entities) — it never writes to the game.
> See `DISCLAIMER.md`.

---

## ARCHIVED — scope experiment closed (2026-12-03)

This repository is **closed** and no longer under active development. The last
files were pushed on **2026-12-03 20:07 +0100** (commit `b851ee8`).

This project was a **scoped experiment** to validate whether a read-only ESP
overlay could be assembled from an in-process IL2CPP/Fusion memory bridge for the
PC build of Pixel Gun 2. It is shared as a documented feasibility study, **not** as
a polished or supported product.

**Last working build:** [`pg2esp_ovl29.dll`] proved the full pipeline — live enemy
boxes over a windowed game, real-camera view-projection, windowed client alignment,
and an SEH-guarded loop that survives page faults without crashing the game. The
final commit (`pg2esp_ovl30`) adds exact `NetworkTransform._renderPosition` reads but
was **not** validated before close.

> The 2026-12-03 session achieved the milestone of boxes rendering and tracking on
> enemy avatars, but exact pixel alignment on players was still being dialed in when
the experiment was closed. See [`docs/reverse-engineering-log.md`](docs/reverse-engineering-log.md)
for the full trajectory, including the walls that were hit and how each was breached.

---

## What works today

- **Working ESP overlay** — a layered, per-pixel-alpha, always-on-top window
  (`WS_POPUP` + `UpdateLayeredWindow`) draws enemy boxes and distance over a
  windowed game, without touching the game's D3D surface. It is a separate
  transparent `HWND`, so the game's render pipeline is never modified.
- **Enemy positions** — recovered read-only from the Fusion simulation:
  `NetworkRunner → Simulation._metaLookup(+0x168)` →
  `NetworkObjectMeta.Instance(+0xF0)` →
  `NetworkObject.NetworkedBehaviours(+0x70)` → scan behaviour bytes for a
  plausible world position (y 0.5–60, |x|,|z|<1e5). Filters placeholder `(N,5,N)`
  records and de-duplicates within 0.25 m.
- **Camera / projection** — captures the game's **real world→clip view-projection
  matrices** directly (perspective `m[15]≈0`, translation populated) and scores each
  by how many enemies project onscreen, picking the actual render camera instead of a
  stray player/prop transform. No guessed FOV needed.
- **Windowed alignment** — the game client offset (`clientAt=(1,31)`, the title bar)
  is read live and the overlay window is pinned to it, so drawn boxes map 1:1 to the
  game surface (the last misalignment bug).
- **Stable in-process injection** — the launcher LoadLibrary-injects the overlay
  module.
- **External read-only backbone** — all runtime reads are plain in-process
  `ReadProcessMemory`; **no IL2CPP field calls on ticks** (those fault from external
  threads) and no writes to the game.

### Current status (frontier)

The render pipeline is complete and stable: detection, camera, projection and the
overlay all work, and the overlay is SEH-guarded (page faults are logged instead of
crashing the game). Tracked in
[`docs/reverse-engineering-log.md`](docs/reverse-engineering-log.md).

---

## Repository layout

```
.
├── CMakeLists.txt
├── src/
│   ├── launcher/PG2Mod.cpp     # external launcher (locate/launch + LoadLibrary inject)
│   ├── module/                 # in-process modules (dll, MSVC x64)
│   │   ├── pg2esp_ovl.cpp      # WORKING ESP overlay (per-pixel-alpha layered window)
│   │   ├── pg2esp.cpp          # position+projection discovery (probe)
│   │   ├── pg2static.cpp       # external static-field reader (auto-locates static_fields)
│   │   ├── pg2vm.cpp           # live camera view-matrix scanner (read-only)
│   │   ├── pg2ent.cpp          # entity-position scanner probe (heap, two-pass)
│   │   ├── pg2run.cpp / pg2sim.cpp  # IL2CPP attach + Simulation/Fusion field probes
│   │   └── pg2hack/pg2sdk/pg2dbg/pg2mark/... # earlier IL2CPP dump/verify modules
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
| `pg2esp_ovl14.dll` | **Working ESP overlay** (layered window, per-enemy boxes + distance, auto-calibrated view/FOV). |
| `pg2esp/pg2vm/pg2ent*.dll` | Position / camera / entity probes (external, read-only). |
| `pg2cheat.dll` | Stable in-process foundation; heartbeat + assembly/class enumeration. |
| `pg2static.dll` | External static-field reader (auto-locates `static_fields@+0xB8`). |
| `pg2run/pg2sim.dll` | IL2CPP thread-attach + Fusion Simulation class/field probes. |
| `pg2read/pg2scan/pg2live/...` | External memory-access + runtime-structure probes. |

## Getting started

- **Requirements:** Windows 10/11 x64, Pixel Gun 2 on Steam, MSVC x64 toolchain.
- **Build:** each source is self-contained (`cl`/CMake) — see `docs/build.md`.
- **Run the ESP overlay** (game open, in a live match):
  1. Start the game and enter a match.
  2. Run the launcher: `PG2Mod.exe "<game exe>" pg2esp_ovl14.dll`.
  3. The overlay draws enemy boxes; press **END**/**ESC** to stop.
- Diagnostic log: `C:\pg2\ovl_log.txt` (sim addr, per-tick entity count, the
  auto-chosen FOV, and per-enemy projected screen coords).

## Roadmap

1. Finish overlay calibration (auto-picker convergence) — in progress.
2. Strip debug logging once boxes track cleanly.
3. Optional: aim assist / silent-aim (same read-only data, projected aim point).
4. Keep docs and offsets in sync after game updates.

## Notes on offsets

- IL2CPP/Fusion field offsets are `build-specific` (recovered via
  [Il2CppDumper](https://github.com/Perfare/Il2CppDumper) and verified with
  `Il2CppInspectorRedux`); regenerate after a game update.
- All runtime access is **read-only**. No gameplay/economy values are written.

## License

MIT — see `LICENSE`.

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
- **Camera view matrix** — pose-scan for an orthonormal 3×3 + translation
  (`m[15]==1`, camera y in body range). Multiple candidate views exist; the overlay
  **auto-calibrates** by scanning up to 8 candidate views × FOV 50–90° and keeps the
  (view, FOV) pair that projects the most enemies in front of the camera.
- **World→screen projection** — perspective projection composed as `proj*view`;
  FOV-autoselect removes the "enemies behind camera / negative clip-w" failure.
- **Stable in-process injection** — the launcher LoadLibrary-injects the overlay
  module.
- **External read-only backbone** — all runtime reads are plain in-process
  `ReadProcessMemory`; **no IL2CPP field calls on ticks** (those fault from external
  threads) and no writes to the game.

### Current status (frontier)

The render pipeline is complete and stable: detection, camera, projection and the
overlay window all work. The remaining iteration is *calibration* — making the
auto-picker converge on the correct (view, FOV) reliably across maps so boxes track
cleanly — tracked in [`docs/reverse-engineering-log.md`](docs/reverse-engineering-log.md).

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

# PSXensus

A PlayStation (PS1) emulator for Volvo Sensus head units: Windows CE 7, ARM, Qt 5.1. It follows
[SensNES](https://github.com/pengee/SensNES) and [SenSNES9x](https://github.com/pengee/SenSNES9x) and reuses their
whole proven pipeline - zig/clang cross build, no-CRT mini-libc, a static single `.exe`, the same VBF/Homebrew
packaging. The engine is [PCSX ReARMed](https://github.com/notaz/pcsx_rearmed) (GPL-2.0, libretro core). No BIOS
and no games are included.

> [!CAUTION]
> **Only play while parked.** Unofficial software can damage the head unit; you use this at your own risk.
> Only play games you have a right to own.

> [!IMPORTANT]
> **Status: building, not yet car-tested.** The app compiles and links clean for the head unit on the shipping
> toolchain, now with the **lightrec dynarec built in** (`pcsx_rearmed_drc` ships enabled). The first on-unit
> run - of the JIT especially - is still ahead; this is not a release.

**For IHU 3.2.** R-Car H2, quad Cortex-A15 - far more PSX than a 1 GHz Cortex-A8 needs. The build stays
A9-safe like its siblings, but v1 is listed for 3.2 only.

## The dynarec gate (how the JIT got here)

PCSX ReARMed's speed comes from an ARM **dynarec**: it emits machine code at runtime, which needs memory that is
both writable and executable, plus a working instruction-cache flush. Windows CE 7 is not documented to allow a
plain app that, and this unit had never been shown to. So:

- **The gate: answered, green.** A [SensusProbe](https://github.com/pengee/SensusProbe) run on the car (2026-12-30)
  proved the unit gives an ordinary app exactly what a JIT needs: a `PAGE_EXECUTE_READWRITE` page whose freshly
  written code runs, the write→execute page flip, and coherent re-execution after `FlushInstructionCache` - the
  precise dance ReARMed's emitter performs. Write protection on executable pages is genuinely enforced, not
  cosmetic - exactly what the coherence story needs.
- **Now:** the **lightrec** JIT (pure C, vendored with the core) is compiled in and ships enabled; the code arena
  comes from one `VirtualAlloc(PAGE_EXECUTE_READWRITE)`. The portable **C interpreter** builds alongside it and is
  one option flip away (`pcsx_rearmed_drc` → `disabled` in `src/libretro_host.c`) should the car ever disagree.
  Clock/NEON/USB-throughput numbers round out on a follow-up probe run; no decision depends on them.

## Install

The same as the other apps: **[Homebrew](https://github.com/aaayd/SPAppstore)** once the store package exists, or a
**FAT32** USB stick with the `.vbf` at its root (car offers a *Gracenote* update - install, then leave the stick in,
lock the car for 4-5 minutes). PSXensus has its own tile and its own saves.

## Play

Everything lives on the USB stick - games, BIOS, memory cards - in one folder named **`PSX`** at its root:

```
USB:\PSX\
├── games\          your CD images (one folder inside is fine)
├── saves\          memory cards, created and kept here automatically
└── scph5501.bin    optional BIOS (scph5500 Japan / 5501 USA / 5502 Europe)
```

Games are CD images; PSXensus lists, from `PSX\games` (and, for loose files, still at the stick top level
and one folder deep):

- a **`.cue` + `.bin`** pair (the pair; the bare `.bin` beside a `.cue` is hidden so CD audio tracks resolve) -
  Redbook **CD audio plays straight off the stick**;
- a **`.pbp`** (one file, compressed; the core reads it through the bundled miniz);
- a bare **`.bin`** (Mode-1 dumps and homebrew with no separate cue).

The memory cards are `.sav` files in `PSX\saves`, one per game - unplug the stick and your progress travels
with it (save states, the quick snapshots, stay inside the app). Tap a game; it goes full screen after a
second, picture 4:3 at the top, the pad below.

| | |
|---|---|
| stick (left) | the analog stick / D-pad; a touch direction is a full deflection |
| □ ○ × △ | the four face buttons, in their colours |
| L1 R1 / L2 R2 | the shoulder buttons and triggers, in two rows up top |
| SELECT, START | as on a pad |
| S1 S2 S3 / Ld1 Ld2 Ld3 | save and load a state, three slots |
| RESET | start the game over |
| MENU | back to the list |

**BIOS:** none ships - the core's **HLE** boots most games. For the best compatibility you can drop one of your own
`scph*.bin` files into the `PSX` folder on the stick (next to `games\`) and it will be used instead.

**Phone controller (later):** the two-axis input is wired so the [PadLink](https://github.com/pengee/Sensus-PadLink)
phone pad can drive the real analog stick; v1 uses the on-screen stick.

## Build

Python 3.9+ and `pip install ziglang`.

```
python build.py engine     # bring the core up file by file (objects only)
python build.py package    # build/pkg: the app folder as it sits on the unit
python build.py repo       #   + packages/ and spappstore.json (Homebrew), --ihu 3.2
python build.py car <XX>   #   + build/car: a VBF for a stick. XX higher than any before
```

`engine/pcsx_rearmed` is vendored at commit `019418e`. The only changes to it are the thumb-host assembly guards
documented in [THIRD-PARTY.md](THIRD-PARTY.md); zig's clang cannot emit ARM-mode code for Windows targets, so those
guards simply select the C paths that already stand beside each `.S`.

## Layout

The engine list and defines live in `build.py` (`engine_files`, `engine_defines`); the libretro host
(path-based load, the option table, the DualShock input) is `src/libretro_host.c`; the game thread and its pacing
is `src/game.c` - all shared in shape with SenSNES9x. `src/psxgate` on the unit's side lives in the SensusProbe
repo (the `psxgate` step), not here.

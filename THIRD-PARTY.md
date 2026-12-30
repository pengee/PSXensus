# Third-party

PSXensus is its own shell over other people's careful work. All of it is open; this is the ledger.

## PCSX ReARMed — GPL-2.0 (this app is GPL-2.0 because of it)

`engine/pcsx_rearmed` — the PlayStation core, vendored at commit `019418e` from
<https://github.com/notaz/pcsx_rearmed> (notaz and contributors; lineage: PCSX, PCSX-Reloaded, PCSX-df,
PCSX-Revolution). The full licence text is in `LICENSE`. Building PSXensus from this repository produces a
GPL-2.0 work; the sources here are it.

Modifications to the core, all of one kind — a thumb host cannot carry ARM-state inline assembly, and zig's
clang will not emit ARM mode for Windows targets at all:

- `libpcsxcore/gte.c`: four guards extended to `!defined(__thumb__)` (two `mac123` helpers, the `LIM` macro,
  the `gteMAC123f` asm dispatch). The portable C paths that upstream keeps beside each one stand instead.
- `plugins/dfsound/spu.c` and `plugins/dfsound/reverb.c`: five `#ifdef HAVE_ARMV5` guards likewise extended,
  so the C mixer, ADPCM decoder, interpolators and reverb run instead of `arm_utils.S`.
- `include/revision.h`: pinned by hand instead of generated from git, since the core is vendored.

No behaviour changes: every patch only steers the same pre-existing C fallbacks.

Bundled inside the core: **libretro-common** (MIT, `deps/libretro-common`), **miniz 3.1.2** (MIT,
`deps/libchdr/deps/miniz-3.1.2`, for PBP containers). (`deps/lightrec`, `deps/lightning`, `deps/libchdr`
proper, `deps/mman` and the assembly files are present in the tree but not compiled into this build —
the dynarec waits for the executable-memory probe, and CHD comes with it.)

## The rest of the app

- The Qt 5.1 HMI shell (view/shell pattern) follows sls13n's sensus-sdk and the Homebrew (SPAppstore) app,
  MIT, as it did for Doom, SensNES and SenSNES9x.
- `tools/deploy-vbf.py` — file-deployment VBF packer, layout by madboydwg (vbf-usb-pack), as for the other apps.
- The unit's own: Qt, OpenGL ES (PowerVR), `IVIExtension.dll`, `coredll.dll` — called, never carried.

## Not shipped, and never will be

No PlayStation BIOS is distributed with PSXensus (the core's HLE boots most games; the user may add a
`scph*.bin` of their own console to the app's data folder). No games are distributed.

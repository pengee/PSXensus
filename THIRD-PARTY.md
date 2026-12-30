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
`deps/libchdr/deps/miniz-3.1.2`, for PBP containers). (`deps/libchdr` proper and `deps/mman` are present
in the tree but not compiled into this build — CHD is not wired yet.)

## The dynarec — lightrec (LGPL-2.1+) and GNU lightning (LGPL-3.0+)

Compiled in since the unit's executable-memory gate came back green (SensusProbe psxgate, 2026-12-30):

- `engine/pcsx_rearmed/deps/lightrec` — notaz's lightrec (COPYING: LGPL-2.1-or-later), the pure-C JIT.
- `engine/pcsx_rearmed/deps/lightning` — notaz's fork of GNU lightning (library code LGPL-3.0-or-later
  per its source headers; COPYING/COPYING.LESSER both ship), the code emitter lightrec builds on.

Both link statically, as the upstream libretro builds of PCSX ReARMed do; the full sources of everything
they touch are this repository, so the relinking condition is met by construction.

Two modifications to the vendored dynarec:

- `libpcsxcore/lightrec/plugin.c`: the code arena comes from `VirtualAlloc` with
  `PAGE_EXECUTE_READWRITE` (measured on the unit) instead of the host's mmap paths, reached through the
  house import thunks `ihu_x_VirtualAlloc`/`ihu_x_VirtualFree` — declared locally, since this file sees
  no windows.h, and the import lib's plain stubs would bake in a relocation our loader cannot apply.
  It also carries temporary field probes (a slice trace and a log flush for the first JIT blocks,
  2026-12-30) that will come out once the JIT is car-verified.
- `deps/lightning/lib/jit_arm.c`: the CPU probe falls back to ARMv7 only under `__ARM_PCS_VFP`,
  which the soft-float MSVC ABI never defines, and Windows CE has no `/proc/cpuinfo` — so the probe
  reported ARMv4 and the emitter steered every version gate to its untested fallback (this was the
  boot-crash of the 2026-12-30 field runs: the IR interpreter booted a game fine while emitted
  code derailed). The patch tells the probe its machine: version 7, which both the Cortex-A15 unit
  and the Cortex-A9 fleet gate are. No instruction beyond v7-minus-division-extension is emitted
  (`extend` stays 0, VFP is not claimed — the generated code stays soft-float and A9-safe).

## compiler-rt builtins — Apache-2.0 with LLVM-exception

`engine/compiler_rt_builtins` — the soft-float and conversion primitives from LLVM's compiler-rt
(`lib/builtins`, llvm-mirror/compiler-rt @ `69445f0`, 2019-10-22; `LICENSE.TXT` vendored beside them):
the add/sub/mul/div/compare/convert helpers that lightning's ARM soft-float tables reference by name
and that a no-CRT Windows CE link cannot get from anywhere else. Compiled with our own flags under
`__ARM_EABI__`, which makes them export the `__aeabi_*` spellings those tables want as well.

Two files in that folder are ours, under this app's GPL-2.0:

- `aeabi_shim.c`: the `__aeabi_*` entries compiler-rt emits through `COMPILER_RT_ALIAS`, which its
  `int_lib.h` deliberately empties on COFF — plain forwards to the very same bodies.
- `aeabi_divmod.S`: `__aeabi_uidivmod`/`__aeabi_idivmod` (quotient in r0 AND remainder in r1 — not
  expressible in plain C), hand-assembled restoring division in the `ihu/divide.s` house style.

## The rest of the app

- The Qt 5.1 HMI shell (view/shell pattern) follows sls13n's sensus-sdk and the Homebrew (SPAppstore) app,
  MIT, as it did for Doom, SensNES and SenSNES9x.
- `tools/deploy-vbf.py` — file-deployment VBF packer, layout by madboydwg (vbf-usb-pack), as for the other apps.
- The unit's own: Qt, OpenGL ES (PowerVR), `IVIExtension.dll`, `coredll.dll` — called, never carried.

## Not shipped, and never will be

No PlayStation BIOS is distributed with PSXensus (the core's HLE boots most games; the user may add a
`scph*.bin` of their own console to the app's data folder). No games are distributed.

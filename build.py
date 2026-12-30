#!/usr/bin/env python3
"""Build PSXensus: PlayStation on the head unit, with PCSX ReARMed (libretro core, C + a little ARM asm).

  python build.py engine     compile the engine objects only - for bringing the core up on the toolchain
  python build.py package    build/pkg: the app folder as it sits on the unit
  python build.py repo       the same, then packages/ and spappstore.json: what Homebrew installs from
  python build.py car <XX>   the same as package, then build/car: a VBF for a USB stick. XX = version letters,
                             higher than those of any VBF installed this way before, Homebrew's included

Needs Python 3.9 or later and `pip install ziglang`. The engine is engine/pcsx_rearmed (GPL-2.0), vendored at
019418e; its file set follows Makefile.libretro + Makefile there for a libretro build, with no assembly compiled
in (all the .S have C fallbacks: interpreter/C GTE/peops GPU, plus the pure-C lightrec dynarec with its lightning
emitter - the unit's executable-memory probe came back green, 2026-12-30). No BIOS and no games are shipped; HLE
boots most games, a real scph* may be dropped into the data folder.
"""
import glob
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import ziglang                                          # dependency anyway (toolchain checks it): we need its clang
ZIGINC = os.path.join(os.path.dirname(ziglang.__file__), "lib", "include")   # the clang builtin headers zig cc injects

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "ihu"))
import manifest  # noqa: E402
import toolchain  # noqa: E402

SDK, OUT, SRC = (os.path.join(HERE, *p) for p in (("ihu", "openihu"), ("build",), ("src",)))
CONF = manifest.read_conf(os.path.join(HERE, "app.conf"))
SUMMARY = "PlayStation for the head unit"
CORE = os.path.join(HERE, "engine", "pcsx_rearmed")
LCOMM = os.path.join(CORE, "deps", "libretro-common")
MINIZ = os.path.join(CORE, "deps", "libchdr", "deps", "miniz-3.1.2")

# the core: OBJS of Makefile minus the ARCH=arm .S (gte_arm, gte_nf_arm, mdec_arm - C fallbacks stand
# when ARCH is not declared), minus the neon GPU and the dynarec (DRC_DISABLE), plus emu_if which the
# Makefile always links. cdrom-async compiles to nothing without its -DUSE_ASYNC_CDROM; we stay in one thread.
ENGINE_CORE = ("libpcsxcore/cdriso.c", "libpcsxcore/cdrom.c", "libpcsxcore/cdrom-async.c",
               "libpcsxcore/cheat.c", "libpcsxcore/database.c", "libpcsxcore/decode_xa.c",
               "libpcsxcore/mdec.c", "libpcsxcore/misc.c", "libpcsxcore/plugins.c", "libpcsxcore/ppf.c",
               "libpcsxcore/psxbios.c", "libpcsxcore/psxcommon.c", "libpcsxcore/psxcounters.c",
               "libpcsxcore/psxdma.c", "libpcsxcore/psxhw.c", "libpcsxcore/psxinterpreter.c",
               "libpcsxcore/psxmem.c", "libpcsxcore/psxevents.c", "libpcsxcore/r3000a.c",
               "libpcsxcore/sio.c", "libpcsxcore/spu.c", "libpcsxcore/gpu.c", "libpcsxcore/pad.c",
               "libpcsxcore/gte.c", "libpcsxcore/gte_nf.c", "libpcsxcore/gte_divider.c",
               "libpcsxcore/new_dynarec/emu_if.c")
# the spu (dfsound) as for libretro: out.o gets HAVE_LIBRETRO, which we define engine-wide anyway
ENGINE_SND = ("plugins/dfsound/dma.c", "plugins/dfsound/freeze.c", "plugins/dfsound/registers.c",
              "plugins/dfsound/spu.c", "plugins/dfsound/out.c", "plugins/dfsound/nullsnd.c")
# the gpu: gpulib + peops (plain C; -fno-strict-aliasing is already engine-wide here)
ENGINE_GPU = ("plugins/gpulib/gpu.c", "plugins/gpulib/vout_pl.c", "plugins/gpulib/prim.c",
              "plugins/dfxvideo/gpulib_if.c")
# miniz stands in for zlib (PBP containers, CHD's zlib codec); the defines per Makefile - only its TU
ENGINE_MINIZ = ("deps/libchdr/deps/miniz-3.1.2/miniz.c",)
# the dynarec: lightrec - a pure-C JIT whose GNU-lightning-backed emitter writes encodings as data,
# so our thumb-only host compiles it fine and the emitted ARM/Thumb2 is produced at runtime.
# Not compiled per the Makefile: reaper.c/recompiler.c (the threaded compiler - with
# LIGHTREC_ENABLE_THREADED_COMPILER=0 every touch point folds dead), the ps3*/mem_wiiu custom maps,
# and sysconf.c (our libc.c answers sysconf). disassembler.c compiles inert without the disassembler.
ENGINE_LIGHTREC = ("deps/lightrec/blockcache.c", "deps/lightrec/constprop.c", "deps/lightrec/disassembler.c",
                   "deps/lightrec/emitter.c", "deps/lightrec/interpreter.c", "deps/lightrec/lightrec.c",
                   "deps/lightrec/memmanager.c", "deps/lightrec/optimizer.c", "deps/lightrec/regcache.c",
                   "deps/lightrec/tlsf/tlsf.c", "libpcsxcore/lightrec/plugin.c")
# GNU lightning as the Makefile builds it: lightning.c #includes the arch encoder (lib/jit_arm.c),
# so there is no separate jit_arm object and this list is the whole library.
ENGINE_LIGHTNING = ("deps/lightning/lib/lightning.c", "deps/lightning/lib/jit_memory.c",
                    "deps/lightning/lib/jit_names.c", "deps/lightning/lib/jit_note.c",
                    "deps/lightning/lib/jit_print.c", "deps/lightning/lib/jit_size.c",
                    "deps/lightning/lib/jit_disasm.c")
# libretro-common: what PLATFORM=libretro + USE_LIBRETRO_VFS=1 pulls in, plus the compat the SNES build
# learned the libc shim needs (strcasestr, snprintf). No physical CDROM (the drive question is not ours),
# no rthreads, no chd yet - HAVE_CHD comes after the core stands up.
ENGINE_LCOMMON = ("compat/compat_posix_string.c", "compat/compat_snprintf.c", "compat/compat_strcasestr.c",
                  "compat/compat_strl.c", "compat/fopen_utf8.c",
                  "encodings/encoding_utf.c", "file/file_path.c", "file/file_path_io.c",
                  "file/retro_dirent.c", "streams/file_stream.c", "streams/file_stream_transforms.c",
                  "string/stdstring.c", "string/rstrtod.c", "time/rtime.c", "vfs/vfs_implementation.c")
# the runtime helpers lightning's generated code calls: the soft-float builtins of compiler-rt
# (Apache-2.0 WITH LLVM-exception), vendored curated in engine/compiler_rt_builtins (LICENSE.TXT in).
# zig's own compiler_rt COFF was tried first and rejected: built -mcpu=cortex_a9 it carries THUMB_MOV32
# base relocations our loader cannot apply, and the pre-T2 CPUs that lack movt fail its build.
# These C files compile under our own flags (no-movt honored) and, with __ARM_EABI__ forced, they
# emit the GCC __aeabi_* names lightning's swf table wants alongside the LLVM-style ones.
ENGINE_SOFTFLOAT = ("adddf3.c", "addsf3.c", "subdf3.c", "subsf3.c", "muldf3.c", "mulsf3.c",
                    "divdf3.c", "divsf3.c", "comparesf2.c", "comparedf2.c",
                    "truncdfsf2.c", "extendsfdf2.c", "fixdfsi.c", "fixsfsi.c",
                    "floatsidf.c", "floatsisf.c", "fp_mode.c",
                    "aeabi_shim.c",                                   # ours: the COFF-empty alias gap
                    "aeabi_divmod.S")                                 # ours: quotient+remainder in one call is asm-only
SOFTFLOAT = os.path.join(HERE, "engine", "compiler_rt_builtins")

# the libretro front; cspace.c without the HAVE_ defines is portable C, plugin.c is the loader stub under NO_DYLIB.
# main.c the Makefile always links too: under NO_FRONTEND its main() is dead weight to /opt:ref, but it is where
# the core's Sys* world (SysMessage, SysReset, the plugin open/close) and emu_core_init/preinit/emu_on_new_cd live.
ENGINE_FRONT = ("frontend/libretro.c", "frontend/cspace.c", "frontend/plugin.c", "frontend/main.c")


def engine_files():
    files = [os.path.join(CORE, f.replace("/", os.sep)) for f in
             ENGINE_CORE + ENGINE_SND + ENGINE_GPU + ENGINE_MINIZ + ENGINE_LIGHTREC + ENGINE_LIGHTNING + ENGINE_FRONT]
    files += [os.path.join(LCOMM, f.replace("/", os.sep)) for f in ENGINE_LCOMMON]
    files += [os.path.join(SOFTFLOAT, f) for f in ENGINE_SOFTFLOAT]
    return sorted(files)


def engine_defines(f):
    """the per-file CFLAGS the Makefile gives, as far as they matter here"""
    d = ["-D__LIBRETRO__", "-DHAVE_LIBRETRO", "-DNO_FRONTEND", "-DNO_DYLIB",
         "-DGPU_PEOPS",
         "-DP_HAVE_MMAP=0",                                   # CE has no mmap: psxmem takes its calloc path
         "-DP_HAVE_POSIX_MEMALIGN=0", "-DDISABLE_MEM_LUTS=0",
         "-DUSE_MINIZ", "-DNDEBUG"]
    # the dynarec, engine-wide as the Makefile does it: LIGHTREC also tells emu_if.c and friends
    # which JIT owns the room (they branch on !DRC_DISABLE && !LIGHTREC for new_dynarec). The
    # psxgate probe (SensusProbe RG, 2026-12-30) proved RWX + coherent rewrite on the unit;
    # ALLOW_LIGHTREC_ON_ARM is mandatory on this arch (plugin.c #errors without it).
    d += ["-DLIGHTREC", "-DLIGHTREC_STATIC",
          "-DLIGHTREC_CUSTOM_MAP=0", "-DLIGHTREC_CODE_INV=0",
          "-DLIGHTREC_ENABLE_THREADED_COMPILER=0",                # single-thread; needs -O to fold the dead calls (we are -O2)
          "-DLIGHTREC_ENABLE_DISASSEMBLER=0", "-DLIGHTREC_NO_DEBUG=1",
          "-DALLOW_LIGHTREC_ON_ARM"]
    if f.endswith("miniz.c"):
        d += ["-DMINIZ_NO_STDIO", "-DMINIZ_NO_DEFLATE_APIS", "-DMINIZ_NO_ARCHIVE_APIS"]
    if "compiler_rt_builtins" in f:                               # the builtins' __aeabi_* alias blocks key on this
        d += ["-D__ARM_EABI__",
              "-D_WIN32"]                                           # int_lib.h COFF branch (alias attribute unsupported); engine runs -U_WIN32
    if os.sep + "lightning" + os.sep in f:                        # Makefile: lightning objects get HAVE_MMAP=P_HAVE_MMAP
        d += ["-DHAVE_MMAP=0"]
        # lightning's jit_arm.c encodes VFP constants with real float compares; the msvc triple's
        # soft-float ABI would route them through GCC's __aeabi_* helpers, which nothing here
        # provides. Granting the VFP feature at codegen level (register args untouched - the MSVC
        # ABI stays) makes clang emit VFPv3 instructions inline: A9-safe, and the register count
        # stays d16 like every house build. Only this library needs it - nothing else has float.
        d += ["-Xclang", "-target-feature", "-Xclang", "+vfp3",
              "-Xclang", "-target-feature", "-Xclang", "-d32",
              "-Xclang", "-target-feature", "-Xclang", "+no-movt"]   # raw clang loses tc.cflags' no-movt too: MOV32 relocs survive into the image and our loader cannot apply them
    return d


def engine_object(f):
    rel = os.path.relpath(f, HERE)                       # the tree mirrored, so names cannot collide
    obj = os.path.join(OUT, "ihu", "engine", rel[:-2] + ".o")
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    return obj


def compile_all(jobs):
    """[(command, source, object)]: all of them, several at a time, if older than any source"""
    newest = max(os.path.getmtime(f) for d in ("src", "ihu") for f in glob.glob(os.path.join(HERE, d, "**", "*.*"), recursive=True)
                 if f.endswith((".h", ".py", ".spec", ".imports")))
    newest = max(newest, os.path.getmtime(os.path.join(HERE, "app.conf")), os.path.getmtime(__file__))
    todo = [j for j in jobs if not os.path.isfile(j[2]) or os.path.getmtime(j[2]) < max(newest, os.path.getmtime(j[1]))]
    print("compiling %d of %d files" % (len(todo), len(jobs)))

    def one(j):
        r = subprocess.run(j[0] + ["-c", "-o", j[2], j[1]], capture_output=True, text=True)
        return r.returncode, os.path.relpath(j[1], HERE) + "\n" + r.stderr.strip() if r.stderr.strip() else ""
    with ThreadPoolExecutor(min(8, os.cpu_count() or 4)) as pool:
        results = list(pool.map(one, todo))
    for code, text in results:
        if text:
            print(text)
    if any(code for code, _ in results):
        sys.exit("FAILED")


def engine_flags(tc):
    # the engine is compiled as for a small Unix: that is the path through it with the fewest assumptions.
    # -ffast-math is the upstream default (gte/spu are written with it); includes follow the Makefile's -I set.
    return (tc.cflags + ["-I", os.path.join(HERE, "ihu", "libc"), "-I", CORE, "-I", os.path.join(CORE, "include"),
                         "-I", os.path.join(LCOMM, "include"), "-I", MINIZ,
                         "-I", os.path.join(CORE, "deps", "lightning", "include"),   # lightning/jit_private.h etc.
                         "-I", os.path.join(CORE, "include", "lightning"),           # the generated lightning.h
                         "-I", os.path.join(CORE, "deps", "lightrec"), "-I", os.path.join(CORE, "include", "lightrec"),
                         "-I", SOFTFLOAT,                                            # fp_libm.h etc. of the vendored builtins
                         "-I", ZIGINC,                                               # clang's own stdint.h etc. (raw clang has no driver to inject them)
                         "-U_WIN32", "-U_MSC_VER", "-U_MSC_BUILD",   # ...and lightrec-private.h reads _MSC_BUILD as "is x86"
                         "-D__GNUC__=4", "-fsigned-char", "-fwrapv",
                         "-fno-strict-aliasing", "-ffast-math",
                         "-DPATH_MAX=1024", "-DFRONTEND_SUPPORTS_RGB565", "-D_POSIX_MONOTONIC_CLOCK"])


def engine_cc(tc, f):
    """lightning compiles under RAW clang: zig's cc driver recomputes the FPU features for this
    triple and undoes the +vfp3 grant (see engine_defines), which sends the VFP compares back out
    as GCC __aeabi_* calls nothing here provides. Raw clang honours the grant; armv7a + -mthumb is
    its spelling of the same machine zig cc drives as thumb-windows-msvc (both COFF, both thumb)."""
    if os.sep + "lightning" + os.sep in f:
        return toolchain.zig("clang") + ["-target", "armv7a-windows-msvc", "-nostdlib", "-mthumb"]
    return tc.cc


def program():
    out = os.path.join(OUT, "ihu")
    os.makedirs(os.path.join(out, "engine"), exist_ok=True)
    tc = toolchain.Ihu(SDK, out)
    tc.imports("coredll", [os.path.join(SDK, "spec", "coredll.spec"), os.path.join(HERE, "ihu", "coredll.spec")])
    tc.cxx_imports("qt", os.path.join(SRC, "qt.imports"))
    tc.cflags.append("-ffile-prefix-map=%s=." % HERE)      # no path of this PC in the program
    engine = engine_flags(tc)
    jobs = [(engine_cc(tc, f) + engine + engine_defines(f) + ["-w"], f, engine_object(f)) for f in engine_files()]
    for f in ("game.c", "sound.c", "libretro_host.c"):      # the libretro world: same flags as the engine
        jobs.append((tc.cc + engine + ["-Wall"], os.path.join(SRC, f), os.path.join(out, f[:-2] + ".o")))
    for f in ("libc.c", "plat.c", "wave.c", "screen.c", "romdb.c"):
        jobs.append((tc.cc + tc.cflags + ["-Wall"], os.path.join(SRC, f), os.path.join(out, f[:-2] + ".o")))
    compile_all(jobs)
    names = ['-DAPP_VERSION=L"%s"' % CONF["VersionName"]]
    for f in ("main.cpp", "shell.cpp"):
        jobs.append((tc.cxx + tc.cflags + tc.cxxflags + names + ["-Wall"], os.path.join(SRC, f), os.path.join(out, f[:-4] + ".o")))
    compile_all(jobs)                                    # the two C++ files after the C ones only by habit
    return tc.link(CONF["ViewProcess"], [j[2] for j in jobs], ["coredll", "qt"])


def package():
    exe = program()
    pkg = os.path.join(OUT, "pkg")
    shutil.rmtree(pkg, ignore_errors=True)
    shutil.copytree(os.path.join(HERE, "qml"), os.path.join(pkg, "qml"))
    for f in glob.glob(os.path.join(HERE, "assets", "*.png")) + [exe, os.path.join(HERE, "LICENSE"), os.path.join(HERE, "THIRD-PARTY.md")]:
        shutil.copy(f, pkg)
    manifest.write_manifest(CONF, os.path.join(pkg, "ManifestFile.ini"))
    print("package folder %s (%d kB)" % (pkg, sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(pkg) for f in fs) // 1024))
    return pkg


def repo():
    pkg, tool = package(), [sys.executable, os.path.join(HERE, "repo-tool.py")]
    if not os.path.isfile(os.path.join(HERE, "spappstore.json")):
        subprocess.check_call(tool + ["init", HERE, "--name", "PSX for Sensus"])
    subprocess.check_call(tool + ["add", HERE, pkg, "--version", CONF["VersionName"], "--summary", SUMMARY,
                                  "--author", "PCSX ReARMed (libretro) / shell: Sensus homebrew", "--ihu", "3.2"])
    subprocess.check_call(tool + ["check", HERE])


def car(letters):
    pkg, out = package(), os.path.join(OUT, "car")
    lzss = os.path.join(OUT, "lzss.exe" if os.name == "nt" else "lzss")
    subprocess.check_call(toolchain.zig("cc") + ["-O2", "-w", "-o", lzss, os.path.join(HERE, "tools", "lzss.c")])
    shutil.rmtree(out, ignore_errors=True)
    subprocess.check_call([sys.executable, os.path.join(HERE, "tools", "deploy-vbf.py"), "pack", pkg, out, "--lzss", lzss,
                           "--sw-version", letters, "--app-version", CONF["VersionName"]])


if __name__ == "__main__":
    a = sys.argv[1:]
    if a == ["engine"]:                                   # bring-up: objects only, no link
        out = os.path.join(OUT, "ihu")
        os.makedirs(os.path.join(out, "engine"), exist_ok=True)
        tc = toolchain.Ihu(SDK, out)
        flags = engine_flags(tc)
        compile_all([(engine_cc(tc, f) + flags + engine_defines(f) + ["-w"], f, engine_object(f)) for f in engine_files()])
    elif a == ["package"]: package()
    elif a == ["repo"]: repo()
    elif len(a) == 2 and a[0] == "car": car(a[1])
    else: sys.exit(__doc__)

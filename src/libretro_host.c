/* libretro_host.c - what PCSX ReARMed asks of a frontend, kept as small as the head unit allows.
 *
 * The core is engine/pcsx_rearmed (libretro target, GPL-2.0). It hands its pictures, sound and questions to us
 * through the six callbacks below; we ask it for frames with retro_run, one per screen. Unlike snes9x, this core
 * reads the game file itself, through stdio and the path we pass in retro_game_info - an ISO is too big to slurp
 * here, and CDDA wants its tracks seeked while playing. The VFS offer is declined: the ordinary stdio path of
 * libretro-common lands in our libc shim.
 *
 * Its options answer from a small table below (not the SNES blanket default): the dynarec ships enabled - the
 * exec-memory questions were measured GREEN on the unit (SensusProbe psxgate, RG, 2026-12-30) - and the memory
 * card rides through the libretro memory API, which is how the battery files of NES and SNES already work.
 * The BIOS answers "auto" for nothing: with no scph*.bin in the PSX folder on the stick the core falls back to
 * its HLE BIOS, so nothing proprietary ships. Everything a user can reach - games, BIOS, memory cards - lives
 * under \UH<number>\PSX on a USB stick; the internal drive is out of the picture by design. */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libretro.h>
#include "plat.h"

#define PSX_DUALSHOCK RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG, 1)   /* the core's RETRO_DEVICE_PSE_DUALSHOCK */

/* the two options the unit cares about, and why:
 *   pcsx_rearmed_drc      "enabled": the PSX-gate probe (SensusProbe RG, 2026-12-30) answered the
 *                         unit's exec-memory questions GREEN - PAGE_EXECUTE_READWRITE allocates, fresh
 *                         code runs there, and rewrites are coherent after FlushInstructionCache, the
 *                         exact sequence lightrec performs. "disabled" stays one edit away if the car
 *                         ever says otherwise; the interpreter builds alongside it.
 *   pcsx_rearmed_memcard1 "libretro": the card comes to us through retro_get_memory_data, and game.c keeps
 *                         it as saves/<game>.sav - one card per game, as the SNES cart batteries */
static const struct { const char *key, *value; } options[] = {
  { "pcsx_rearmed_drc", "enabled" },
  { "pcsx_rearmed_memcard1", "libretro" },
};

static unsigned pixfmt = 0;                                /* what the core last asked the picture to be; this core
                                                              says RGB565 once, in retro_load_game */
static struct retro_system_av_info av;
static unsigned sample_rate = 44100;                       /* the SPU rate; the AV info confirms it per boot */

static void cb_log(enum retro_log_level level, const char *fmt, ...)
{
  char line[512];
  va_list ap;
  (void)level;
  __builtin_va_start(ap, fmt);
  vsnprintf(line, sizeof line, fmt, ap);
  __builtin_va_end(ap);
  plat_log(line);
}

static void cb_message(const char *text)
{
  plat_log(text);
  memcpy(game_notice, text, sizeof game_notice - 1);
  game_notice[sizeof game_notice - 1] = 0;
  game_notices++;
}

static bool cb_environment(unsigned cmd, void *data)
{
  switch (cmd) {
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
    enum retro_pixel_format f = *(const enum retro_pixel_format *)data;
    if (f == RETRO_PIXEL_FORMAT_XRGB8888 || f == RETRO_PIXEL_FORMAT_RGB565) { pixfmt = (unsigned)f; return true; }
    return false; }
  case RETRO_ENVIRONMENT_SET_GEOMETRY:
  case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
    av = *(const struct retro_system_av_info *)data;       /* the PSX re-sends these when a game changes mode */
    if (av.timing.sample_rate > 1000.0) sample_rate = (unsigned)(av.timing.sample_rate + 0.5);
    return true;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
  case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: {
    static char dir[600];
    wchar_t root[600];
    if (psx_root(root, (int)(sizeof root / sizeof root[0]))) {
      int i = 0;                                           /* the path is ASCII: \UH<number>\PSX */
      while (root[i] && i < (int)sizeof dir - 1) { dir[i] = (char)root[i]; i++; }
      dir[i] = 0;                                          /* a scph*.bin at the PSX root on the stick is found and used:
                                                              the internal drive is out of a typical user's reach */
    } else strcpy(dir, "data");                            /* no stick: the app's own data folder, as before */
    *(const char **)data = dir;
    return true; }
  case RETRO_ENVIRONMENT_GET_LANGUAGE:
    *(unsigned *)data = 1;                                 /* retro_language: English */
    return true;
  case RETRO_ENVIRONMENT_GET_VARIABLE: {
    struct retro_variable *var = data;
    for (unsigned i = 0; i < sizeof options / sizeof *options; i++)
      if (!strcmp(var->key, options[i].key)) { var->value = options[i].value; return true; }
    var->value = 0;
    return false;                                          /* everything else keeps the core's own default */
  }
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
    ((struct retro_log_callback *)data)->log = cb_log;
    return true;
  case RETRO_ENVIRONMENT_SET_MESSAGE:
    cb_message(((const struct retro_message *)data)->msg);
    return true;
  case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
    cb_message(((const struct retro_message_ext *)data)->msg);
    return true;
  case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
  case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
  case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
  case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
  case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:
  case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
  case RETRO_ENVIRONMENT_SET_VARIABLE:
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
    return true;                                           /* nothing of it concerns a screen with its own buttons */
  default:
    return false;                                          /* GET_INPUT_BITMASKS, GET_VARIABLE_UPDATE, the framebuffer
                                                              and AV-enable questions, the audio-status offers, the VFS:
                                                              declined, and the core does it the ordinary way.
                                                              GET_CACHE_INTERFACE joins this list the day the dynarec
                                                              is on: its flush will be FlushInstructionCache */
  }
}

static void cb_video(const void *data, unsigned width, unsigned height, size_t pitch)
{
  if (!data) return;                                       /* a repeated frame: the screen already shows it */
  game_write_frame(data, (int)pitch, (int)width, (int)height, pixfmt == 2 /* RGB565 */);
}

static size_t cb_audio_batch(const int16_t *data, size_t samples)
{
  sound_push((const short *)data, (int)samples);
  return samples;                                          /* what we did not keep, we keep quiet about */
}

static void cb_audio_sample(int16_t left, int16_t right)
{
  short frame[2] = { left, right };
  sound_push(frame, 1);
}

static void cb_input_poll(void) {}

/* The touch pad speaks digital; the core is set to a DualShock, so it also asks for the sticks. A digital
 * direction becomes a full deflection, which is how every pad-without-sticks played these games anyway.
 * (PadLink's phone can bring real analog axes along later: padlink_axis(0..3), waiting in SensNES.) */
static int16_t stick_axis(int neg_bit, int pos_bit)
{
  return (int16_t)((game_pad_bit(pos_bit) ? 32767 : 0) - (game_pad_bit(neg_bit) ? 32768 : 0));
}

static int16_t cb_input_state(unsigned port, unsigned device, unsigned index, unsigned id)
{
  if (port != 0) return 0;
  if (device == RETRO_DEVICE_JOYPAD && index == 0 && id < 16) return game_pad_bit((int)id);
  if (device == RETRO_DEVICE_ANALOG && index == RETRO_DEVICE_INDEX_ANALOG_LEFT) {
    if (id == RETRO_DEVICE_ID_ANALOG_X) return stick_axis(PAD_LEFT, PAD_RIGHT);
    if (id == RETRO_DEVICE_ID_ANALOG_Y) return stick_axis(PAD_UP, PAD_DOWN);   /* up is negative, as RetroPad wants */
  }
  return 0;
}

/* ---- the way in: the core's own entry points, declared by libretro.h ---- */

/* PSXensus diagnostics (2026-12-30, field: emitted code derails the PC at boot, then the AB run
 * hit the WatchDog reset before any log copy ran). clang on this target has no __try, so the
 * tools are: plat_log_flush() — the log reaches the stick BEFORE the risky call, so the verdict
 * survives even a full IHU reset — and the lightrec slice trace in the plugin.
 * The selftest proves the one step psxgate did not cover: lightrec emits ARM-state code through
 * lightning while this app is all Thumb — a Thumb C call (blx) into ARM words on a RWX page
 * that return via BX lr. */
void *ihu_x_VirtualAlloc(void *addr, unsigned size, unsigned allocation_type, unsigned protect);
int ihu_x_FlushInstructionCache(void *hProcess, const void *base, unsigned size);
static void jit_selftest(void)
{
  unsigned int *p = ihu_x_VirtualAlloc(0, 4096, 0x00001000 /*COMMIT*/, 0x40 /*RWX*/);
  int (*f)(void);
  int got = -1;
  if (!p) { plat_log("jit-selftest: no RWX page"); return; }
  p[0] = 0xE3A0002Au;                                       /* ARM: mov r0, #42 */
  p[1] = 0xE12FFF1Eu;                                       /* ARM: bx lr       */
  ihu_x_FlushInstructionCache((void *)-1, p, 4096);
  f = (int (*)(void))(void *)p;                             /* even pointer: blx enters ARM state */
  plat_log("jit-selftest: calling ARM page now");
  plat_log_flush();                                         /* must be on the stick if the call resets the unit */
  got = f();
  plat_log("jit-selftest: ARM returned");
  { char line[160];
    snprintf(line, sizeof line, "jit-selftest: page %p value %d (want 42)%s",
             (void *)p, got, got == 42 ? "" : " <-- ARM MODE PROBLEM");
    plat_log(line); }
}

int host_boot(const char *path)
{
  static int wired;
  struct retro_game_info gi;
  if (!wired) {
    jit_selftest();
    retro_set_environment(cb_environment);
    retro_set_video_refresh(cb_video);
    retro_set_audio_sample(cb_audio_sample);
    retro_set_audio_sample_batch(cb_audio_batch);
    retro_set_input_poll(cb_input_poll);
    retro_set_input_state(cb_input_state);
    retro_init();
    wired = 1;
  }
  memset(&gi, 0, sizeof gi);
  gi.path = path;                                          /* the core opens it itself, and seeks in it while playing */
  if (!retro_load_game(&gi)) return 0;
  /* What RetroArch always does after a load, and what the core waits for before it polls any pad:
   * without these the pad stays NONE. The second port keeps the core's pad1 checks quiet for now. */
  retro_set_controller_port_device(0, PSX_DUALSHOCK);
  retro_set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
  retro_get_system_av_info(&av);
  if (av.timing.sample_rate > 1000.0) sample_rate = (unsigned)(av.timing.sample_rate + 0.5);
  plat_log("the core is up");
  return 1;
}

void host_unboot(void) { retro_unload_game(); }

void host_frame(void) { retro_run(); }                    /* its deaths are traced + flushed by the plugin probes */

double host_fps(void)
{
  double f = av.timing.fps;
  return f > 10.0 && f < 400.0 ? f : 60.0;                 /* PAL games report their 50 here, and are paced by it */
}

unsigned host_sample_rate(void) { return sample_rate; }    /* 44100, the SPU's own beat */

size_t host_state_size(void) { return retro_serialize_size(); }
int host_state_get(void *buf, size_t n) { return retro_serialize(buf, n) ? 1 : 0; }
int host_state_put(const void *buf, size_t n) { return retro_unserialize(buf, n) ? 1 : 0; }

void *host_sram(size_t *n)
{
  *n = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);       /* the memory card, as the option table asked (MCD_SIZE) */
  return retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
}

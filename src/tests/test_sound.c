/* tests for sdl_audio.c, with a made-up clock and input device, and
   stand-ins for the rest of bomb: no sound, no screen */
#include <SDL.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>
#include "siggen.h"

/* ---- the clock and the device ---- */
static double ms = 1000;
static Uint32 fake_ticks(void) { return (Uint32) ms; }

static struct {
  int there;                 /* an input exists */
  SDL_AudioDeviceID id;      /* the one open now; 0 = none */
  int running, opens;
  SDL_AudioSpec spec;
} dev;
static SDL_AudioDeviceID last_id = 1;

static int fake_init(Uint32 flags) { return 0; }
static int fake_count(int capture) { return dev.there; }
static const char *fake_name(int i, int capture) { return "Test Input"; }
static SDL_AudioDeviceID fake_open(const char *name, int capture,
                                   const SDL_AudioSpec *want,
                                   SDL_AudioSpec *have, int changes) {
  dev.opens++;
  if (!dev.there) return SDL_SetError("no input"), 0;
  dev.spec = *want;
  *have = *want;
  dev.running = 0;
  return dev.id = ++last_id;
}
static void fake_close(SDL_AudioDeviceID id) { if (id == dev.id) dev.id = 0; }
static void fake_pause(SDL_AudioDeviceID id, int p) {
  if (id == dev.id) dev.running = !p;
}
static void fake_lock(SDL_AudioDeviceID id) {}

#define SDL_GetTicks fake_ticks
#define SDL_InitSubSystem fake_init
#define SDL_GetNumAudioDevices fake_count
#define SDL_GetAudioDeviceName fake_name
#define SDL_OpenAudioDevice fake_open
#define SDL_CloseAudioDevice fake_close
#define SDL_PauseAudioDevice fake_pause
#define SDL_LockAudioDevice fake_lock
#define SDL_UnlockAudioDevice fake_lock
#include "../sdl_audio.c"

/* ---- stand-ins ---- */
double fps = 80, static_energy = 1;
rule_t rule;
board_t board[2], board2[2];
int dbuf, nosound = 0, auto_mode = 0, self_play_enabled = 0;
int sound_present = 0;
image8_t fb;
static unsigned char fbmem[320 * 200];
int current_cmap[256 * 3];
static int flashes = 0;
static char said[8][200];                /* the last messages */
static int nsaid = 0;
int rule_symmetry(int r) { return sym_one; }
void pulse_cmap_white() { flashes++; }
void pulse_cmap_rotate() { flashes++; }
void pulse_cmap_soft(double s) { flashes++; }
void glyph_imprint(double s) {}
void sound_section_change(void) {}
void iris_listen(const analysis_t *a, int beats) {}
void tune_frame(const analysis_t *a, double f) {}
void tune_poll(double f) {}
void scope_listen(const analysis_t *a, double dt) {}
void scope_auto(const analysis_t *a) {}
void sdl_message(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(said[nsaid++ % 8], 200, fmt, ap);
  va_end(ap);
}

#ifdef FAKE_BTRACK
/* a beat tracker that is always right, to check a build that has one but
   no aubio */
void btrack_init(int hop) {}
int btrack_feed(double odf) {
  static double hops = 10;               /* not on the kick itself */
  double beat = 0.5 * 44100 / 512;       /* 120 bpm */
  if (++hops < beat) return 0;
  hops -= beat;
  return 1;
}
double btrack_tempo(void) { return 120; }
#endif

/* ---- the music ---- */
enum { QUIET, MUSIC };
static int playing = MUSIC;
static long sample = 0;
static unsigned seed = 1;

/* a kick at 120 bpm, a hat between, and a soft note */
static void music(short *b, int n) {
  int i;
  for (i = 0; i < n; i++, sample++) {
    double t = sample / 44100.0, p = fmod(t, 0.5), v = 0;
    if (playing == MUSIC)
      v = 12000 * exp(-p * 14) * sin(2 * M_PI * 60 * p) +
          3000 * exp(-fmod(t + 0.25, 0.5) * 50) * sg_rand(&seed) +
          1500 * sin(2 * M_PI * 220 * t);
    b[i] = sg_clip(floor(v + 0.5));
  }
}

static int beats, frames;
static void run(double secs) {
  static double due = 0;
  int i, n = (int) (secs * 80);
  short b[256];
  beats = 0;
  for (i = 0; i < n; i++) {
    ms += 1000 / 80.0;
    for (due += 44100 / 80.0; due >= 256; due -= 256)
      if (dev.there && dev.id && dev.running) {
        music(b, 256);
        dev.spec.callback(dev.spec.userdata, (Uint8 *) b, sizeof b);
      }
    get_sound();
    beats += analysis_get()->beat;
    sdl_sound_frame(frames++);
  }
}

static void start(int with_input) {
  static int first = 1;
  memset(&rule, 0, sizeof rule);
  rule.mask = 255;
  rule.bsize = 5;
  fb.p = fbmem; fb.stride = fb.width = 320; fb.height = 200;
  playing = MUSIC;
  dev.there = with_input;
  if (!first) exit_sound();
  first = 0;
  init_sound();
  analysis_reset();
  tempo_from_taps = 0;
  tempo_bpm = 0;
  ntaps = 0;
  nsaid = 0;
}

static void tap(double gap_ms) {
  ms += gap_ms;
  sdl_tap_tempo();
}

/* ---- tests ---- */

/* a key that bounces isn't a tap: two in one millisecond used to give an
   endless tempo, and a division by zero on the next frame */
static void test_tap_bounce(void) {
  start(0);
  tap(5000);
  tap(0);
  assert(!tempo_from_taps && tempo_bpm == 0);
  sdl_sound_frame(frames++);
  tap(500);
  tap(60);
  tap(440);
  tap(149);
  tap(351);
  assert(fabs(tempo_bpm - 120) < 0.5);
  sdl_sound_frame(frames++);
  puts("PASS test_tap_bounce");
}

/* the beat tracker's tempo, as analysis_t gives it, in bpm */
static double heard_bpm(void) { return 60 + 120 * analysis_get()->tempo; }

/* taps 80 bpm over music at 120 */
static void tap_80(void) {
  int i;
  for (i = 0; i < 4; i++) tap(750);
  assert(tempo_from_taps && fabs(tempo_bpm - 80) < 0.5);
}

/* a tapped tempo gives way to the music's own a minute after the last tap */
static void test_tap_expires(void) {
  start(1);
  run(20);
  tap_80();
  run(59);
  assert(tempo_from_taps && fabs(heard_bpm() - 80) < 1);
  tap(750);                              /* another tap: a minute from here */
  run(50);
  assert(tempo_from_taps);
  run(12);
  assert(!tempo_from_taps && fabs(tempo_bpm - 80) > 10);
  assert(!analysis_has_tracker() || fabs(heard_bpm() - 80) > 10);
  puts("PASS test_tap_expires");
}

/* ... or when the sound rests: the next song isn't at the tapped tempo */
static void test_tap_ends_at_rest(void) {
  start(1);
  run(10);
  tap_80();
  run(5);
  assert(tempo_from_taps);
  playing = QUIET;
  run(2);
  assert(!tempo_from_taps && tempo_bpm == 0);
  tap_80();                              /* tapped in the pause: it counts */
  run(2);
  assert(tempo_from_taps);
  playing = MUSIC;
  run(5);
  assert(tempo_from_taps);
  puts("PASS test_tap_ends_at_rest");
}

/* with no sound input the taps are all there is: they go on */
static void test_tap_without_input(void) {
  start(0);
  sound_start_classic();
  tap_80();
  run(100);
  flashes = 0;
  run(30);
  assert(tempo_from_taps && flashes >= 39 && flashes <= 41);
  puts("PASS test_tap_without_input");
}

/* leaving listen mode for classic leaves none of its warp or dimmed static */
static void test_classic_is_plain(void) {
  start(1);
  set_patch(&p_listen);
  warp_style_set(WS_SPIRAL);
  run(10);
  assert(warp_echo > 0.1 && warp_zoom > 0.1 && static_energy < 1);
  set_patch(&p_file);                    /* empty: ^B goes on to classic */
  run(1);
  assert(static_energy < 1);
  sound_cycle_patch();
  assert(!sound_patch);
  run(1);
  assert(warp_echo == 0 && warp_zoom == 0 && warp_rot == 0 && warp_amt == 0);
  assert(static_energy == 1);
  puts("PASS test_classic_is_plain");
}

/* one beat a beat, not the tracker's and bomb's own kick as well */
static void test_beats_counted_once(void) {
  int grid;
  start(1);
  sound_start_bands();
  run(15);
  grid = grid_beat_count;
  run(30);
  printf("  %d beats, %d on the grid, in 30 s at 120 bpm\n", beats,
         grid_beat_count - grid);
  assert(beats >= 50 && beats <= 70);
  assert(grid_beat_count - grid >= 50 && grid_beat_count - grid <= 70);
  puts("PASS test_beats_counted_once");
}

/* the patch file's name may go away once it is loaded (bomb-ctl's does), and
   a file that can't be read leaves the last one loaded and watched */
static void test_patch_name_kept(void) {
  char file[] = "/tmp/bomb_sound_XXXXXX", *name;
  int fd = mkstemp(file);
  assert(fd >= 0);
  assert(write(fd, "beat flash 1\n", 13) == 13);
  close(fd);
  start(0);
  name = strdup(file);
  assert(sound_load_patch_file(name));
  free(name);
  assert(!sound_load_patch_file("/tmp/no such patch"));
  assert(sound_patch == &p_file && p_file.n == 1);
  run(3);                                /* looks at the file each second */
  assert(!strcmp(patch_path, file));
  unlink(file);
  puts("PASS test_patch_name_kept");
}

int main(void) {
  test_tap_bounce();
  test_tap_expires();
  test_tap_ends_at_rest();
  test_tap_without_input();
  test_classic_is_plain();
  test_beats_counted_once();
  test_patch_name_kept();
  exit_sound();
  return 0;
}

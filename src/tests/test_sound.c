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
  int stuck;                 /* open, but gives no samples */
  int slow;                  /* opening it takes this many real ms */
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
  if (dev.slow) SDL_Delay(dev.slow);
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
static int black = 0;
int bomb_black(void) { return black; }
int rot_active = 0, camera_active = 0, word_active = 0;
int bomb_cmap_rest(int i) { return 255; }
void pulse_cmap_white() { flashes++; }
void pulse_cmap_rotate() { flashes++; }
void pulse_cmap_soft(double s) { flashes++; }
void glyph_imprint(double s) {}
void sound_section_change(void) {}
void iris_listen(const analysis_t *a, int beats) {}
void garden_listen(const analysis_t *a, int beats) {}
int iris_w = 960, iris_h = 600;
void mover_listen(const analysis_t *a, int beats) {}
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
enum { QUIET, MUSIC, PIANO };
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
    if (playing == PIANO) v = 400 * gen_piano(sample, 0);   /* soft */
    b[i] = sg_clip(floor(v + 0.5));
  }
}

static int beats, frames;
static double worst_ms;      /* the longest frame, in real time */

/* time stands still for a retry that opens the input in the background */
static void let_it_open(void) {
  int i;
  for (i = 0; snd_opener && !SDL_AtomicGet(&snd_opened) && i < 2000; i++)
    SDL_Delay(1);
}

static void frame_at(int pause) {
  double hz = (double) SDL_GetPerformanceFrequency() / 1000, t;
  t = (double) SDL_GetPerformanceCounter();
  get_sound();
  beats += analysis_get()->beat;
  sdl_sound_frame(frames++);
  t = ((double) SDL_GetPerformanceCounter() - t) / hz;
  if (t > worst_ms) worst_ms = t;
  if (pause) let_it_open();
}

static void run(double secs) {
  static double due = 0;
  int i, n = (int) (secs * 80);
  short b[256];
  beats = 0;
  worst_ms = 0;
  for (i = 0; i < n; i++) {
    ms += 1000 / 80.0;
    for (due += 44100 / 80.0; due >= 256; due -= 256)
      if (dev.there && dev.id && dev.running && !dev.stuck) {
        music(b, 256);
        dev.spec.callback(dev.spec.userdata, (Uint8 *) b, sizeof b);
      }
    frame_at(!dev.slow);
  }
}

static void start(int with_input) {
  static int first = 1;
  memset(&rule, 0, sizeof rule);
  rule.mask = 255;
  rule.bsize = 5;
  fb.p = fbmem; fb.stride = fb.width = 320; fb.height = 200;
  playing = MUSIC;
  if (!first) exit_sound();
  first = 0;
  dev.there = with_input;
  dev.stuck = dev.slow = dev.opens = 0;
  start_chosen = 0;
  free(patch_path);
  patch_path = 0;
  set_patch(&p_bands);
  startup_msg[0] = 0;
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
  assert(tempo_now() == tempo_bpm);      /* taps come first */
  tap(750);                              /* another tap: a minute from here */
  run(50);
  assert(tempo_from_taps);
  run(12);
  assert(!tempo_from_taps && fabs(tempo_bpm - 80) > 10);
  assert(!analysis_has_tracker() || fabs(heard_bpm() - 80) > 10);
#ifdef FAKE_BTRACK
  tempo_bpm = 90;
  assert(tempo_now() == 120);            /* then the beat tracker */
#endif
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
  black = 1;                             /* faded to black: none on that */
  flashes = 0;
  run(5);
  black = 0;
  assert(!flashes);
  puts("PASS test_tap_without_input");
}

/* an input lost mid-show: taps carry on, before or after the loss, until
   the input is back */
static void test_tap_with_input_lost(void) {
  start(1);
  sound_start_default();
  tap_80();
  run(5);
  dev.there = 0;
  sound_input_removed(dev.id);
  run(10);
  assert(tempo_from_taps);               /* tapped before the loss */
  tap_80();
  run(80);
  flashes = 0;
  run(20);
  assert(tempo_from_taps && flashes >= 24 && flashes <= 29);
  dev.there = 1;
  run(10);
  assert(!tempo_from_taps);              /* back: the music's own tempo */
  puts("PASS test_tap_with_input_lost");
}

/* the picture and the warp's trails move with the music only while motion
   is on, whatever the warp style, and come to rest with the music */
static void test_warp_moves(void) {
  double z0 = 9, z1 = -9, r0 = 9, r1 = -9;
  int i;
  start(1);
  set_patch(&p_listen);
  warp_style_set(WS_SMEAR);              /* has no motion of its own */
  motion_set(0);
  run(10);
  assert(warp_echo > 0.1 && warp_zoom == 0 && warp_rot == 0);
  z0 = warp_echo;
  rule.rule = rule_garden;               /* thinner trails, but some */
  run(1);
  assert(warp_echo > 0.3 * z0 && warp_echo < 0.8 * z0);
  rule.rule = 0;
  run(1);
  z0 = 9;
  assert(sound_view_zoom == 1 && sound_view_turn == 0);
  motion_set(1);
  run(5);
  for (i = 0; i < 80 * 16; i++) {
    run(1 / 80.0);
    if (warp_zoom < z0) z0 = warp_zoom;
    if (warp_zoom > z1) z1 = warp_zoom;
    if (warp_rot < r0) r0 = warp_rot;
    if (warp_rot > r1) r1 = warp_rot;
  }
  assert(z0 < -0.05 && z1 > 0.05 && r0 < -0.1 && r1 > 0.1);
  warp_style_set(WS_NONE);
  run(0.1);
  assert(warp_echo == 0 && sound_view_zoom > 1.01);   /* no trails, but moves */
  warp_style_set(WS_SMEAR);
  playing = QUIET;
  run(20);
  assert(fabs(warp_zoom) < 0.01 && fabs(warp_rot) < 0.01);
  assert(sound_view_zoom == 1 && sound_view_turn == 0);
  playing = MUSIC;
  run(10);
  assert(sound_view_zoom > 1.01);
  set_patch(&p_bands);                   /* bands stays as it was */
  run(12);
  assert(sound_view_zoom == 1 && sound_view_turn == 0);
  motion_set(0);
  puts("PASS test_warp_moves");
}

/* big bass hits turn the sway, the colours or the way things travel round,
   in listening patches only */
static void test_bass_flips(void) {
  int i, k, turned[FLIP_N] = { 0, 0, 0 };
  start(1);
  set_patch(&p_listen);
  warp_style_set(WS_FLOW);
  motion_set(1);
  for (i = 0; i < 240; i++) {
    run(0.5);
    for (k = 0; k < FLIP_N; k++) turned[k] |= ws_flips.way[k] < -0.9;
  }
  assert(turned[FLIP_SWAY] && turned[FLIP_TRAVEL]);
  ws_flips.dir[FLIP_COLOR] = ws_flips.dir[FLIP_TRAVEL] = -1;
  set_patch(&p_bands);
  run(1);
  assert(sound_cycle_way == 1 && sound_travel_way == 1);
  motion_set(0);
  puts("PASS test_bass_flips");
}

/* each time liquid comes on it has a new look; the older patches, which may
   ripple the warp themselves, don't pick any */
static void test_liquid_looks(void) {
  int first;
  start(1);
  memset(&liquid_now, 0, sizeof(liquid_now));
  set_patch(&p_bands);
  warp_style_set(WS_LIQUID);
  run(1);
  assert(liquid_now.shape == 0 && liquid_now.clock > 0.5);
  set_patch(&p_listen);
  warp_style_set(WS_SMEAR);
  run(1);
  assert(liquid_now.shape == 0);
  warp_style_set(WS_LIQUID);
  run(1);
  first = liquid_now.shape;
  assert(first);
  warp_style_set(WS_SMEAR);
  run(1);
  assert(liquid_now.shape == first);
  warp_style_set(WS_LIQUID);
  run(1);
  assert(liquid_now.shape && liquid_now.shape != first);
  puts("PASS test_liquid_looks");
}

/* soft and vivid fade into each other; a new look is vivid more often the
   louder the music is, but never always */
static void test_vivid_colors(void) {
  int i;
  start(1);
  set_patch(&p_listen);
  vivid_set(0);
  run(3);
  assert(!vivid_get() && patch_vivid == 0);
  vivid_toggle();
  run(0.5);
  assert(vivid_get() && patch_vivid > 0.1 && patch_vivid < 0.6);
  run(3);
  assert(patch_vivid == 1 && dest_vivid == 1);
  for (i = 0; i < 2; i++) {
    analysis_t *a = (analysis_t *) analysis_get();
    double was = a->intensity;
    int k, n = 0;
    a->intensity = i ? 1 : 0;
    for (k = 0; k < 2000; k++) { vivid_pick(); n += vivid_get(); }
    a->intensity = was;
    if (i) assert(n > 1550 && n < 1850); else assert(n > 300 && n < 500);
  }
  vivid_set(0);
  run(3);
  assert(patch_vivid == 0);
  puts("PASS test_vivid_colors");
}

/* a soft piano, with no beat: its notes move the picture, no made-up beats
   flash, and auto mode doesn't leave a view bare */
/* over secs: how far the zoom goes, and the most it changes in a second */
static void zoom_over(double secs, double *lo, double *hi, double *fastest) {
  double was[8] = { 0 };
  int i;
  *lo = 9; *hi = -9; *fastest = 0;
  for (i = 0; i < 80 * secs; i++) {
    run(1 / 80.0);
    if (fabs(warp_zoom) < *lo) *lo = fabs(warp_zoom);   /* either way */
    if (fabs(warp_zoom) > *hi) *hi = fabs(warp_zoom);
    if (i >= 8 && 10 * fabs(warp_zoom - was[i % 8]) > *fastest)
      *fastest = 10 * fabs(warp_zoom - was[i % 8]);     /* in 0.1 s */
    was[i % 8] = warp_zoom;
  }
}

static void test_piano(void) {
  double lo, hi, fast, lo2, hi2, fast2;
  start(1);
  set_patch(&p_listen);
  warp_style_set(WS_FLOW);
  motion_set(0);
  playing = PIANO;
  gen_piano(sample, 1);
  run(20);
  flashes = 0;
  zoom_over(10, &lo, &hi, &fast);
  printf("  piano: zoom %.2f..%.2f, %.2f a second, %d flashes\n", lo, hi, fast, flashes);
  assert(lo > 0.1 && hi - lo > 0.05);
  assert(flashes == 0);
  auto_mode = self_play_enabled = 1;
  warp_style_set(WS_NONE);
  motion_set(0);
  run(15);
  assert(motion_get() && warp_style_get() != WS_NONE);
  auto_mode = self_play_enabled = 0;
  motion_set(0);
  playing = MUSIC;
  warp_style_set(WS_FLOW);
  run(15);
  flashes = 0;
  zoom_over(5, &lo2, &hi2, &fast2);
  printf("  drums: zoom %.2f..%.2f, %.2f a second\n", lo2, hi2, fast2);
  assert(hi < hi2 && fast < 0.5 * fast2);        /* calm music, calm picture */
#ifdef FAKE_BTRACK
  assert(flashes >= 8);                  /* a real beat flashes again */
#endif
  puts("PASS test_piano");
}

/* auto mode turns motion on and off; with it off, only the key does */
static void test_motion_in_auto(void) {
  int i, on = 0;
  start(1);
  set_patch(&p_listen);
  motion_set(0);
  auto_mode = self_play_enabled = 1;
  for (i = 0; i < 300; i++) { run(1); on += motion_get(); }
  auto_mode = self_play_enabled = 0;
  assert(on > 45 && on < 220);
  motion_set(0);
  run(120);
  assert(!motion_get());
  motion_toggle();
  assert(motion_get());
  run(120);
  assert(motion_get());
  motion_set(-1);                        /* a look that doesn't say */
  assert(motion_get());
  motion_set(0);
  puts("PASS test_motion_in_auto");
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

static int heard_say(const char *what) {
  int i, n = 0;
  for (i = 0; i < nsaid && i < 8; i++) n += strstr(said[i], what) != 0;
  return n;
}

/* the input goes away in the middle of a song, and comes back */
static void lose_and_find(int removed) {
  patch_t *mode;
  start(1);
  sound_start_default();
  mode = sound_patch;
  run(20);
  assert(!nsaid && analysis_get()->intensity > 0.2);
  if (removed) {                         /* SDL says so */
    short last[256];
    music(last, 256);                    /* heard since the last frame */
    dev.spec.callback(dev.spec.userdata, (Uint8 *) last, sizeof last);
    dev.there = 0;
    sound_input_removed(dev.id + 7);     /* another one */
    assert(!nsaid);
    sound_input_removed(dev.id);
  } else {                               /* it just goes quiet */
    dev.stuck = 1;
    run(0.4);
    assert(!nsaid);
    run(0.2);
  }
  assert(nsaid == 1 && heard_say("lost") == 1);
  run(2);
  assert(analysis_resting() && sound_level == 0 && band_level[0] == 0);
  assert(analysis_get()->level == 0 && beats <= 1);
  dev.there = 0;
  dev.opens = 0;
  run(30);                               /* tries again, and says nothing */
  assert(dev.opens >= 9 && dev.opens <= 11);
  assert(nsaid == 1 && sound_present && sound_patch == mode);
  dev.there = 1;
  dev.stuck = 0;
  run(4);
  assert(nsaid == 2 && heard_say("back") == 1 && sound_patch == mode);
  run(15);
  assert(nsaid == 2 && beats > 20 && analysis_get()->intensity > 0.2);
}

static void test_input_lost(void) {
  lose_and_find(0);
  lose_and_find(1);
  puts("PASS test_input_lost");
}

/* a screen that stands still for a while (a dragged window, sleep) isn't a
   lost input, and samples that come back by themselves are taken up */
static void test_input_not_lost(void) {
  start(1);
  run(5);
  ms += 60000;
  run(5);
  assert(!nsaid);
  dev.stuck = 1;
  run(1);
  dev.stuck = 0;
  dev.opens = 0;
  run(1);
  assert(nsaid == 2 && heard_say("back") && dev.opens == 0);
  puts("PASS test_input_not_lost");
}

/* opening an input can take a while: the picture goes on meanwhile */
static void test_retry_does_not_stall(void) {
  int i;
  start(1);
  run(2);
  dev.there = 0;
  sound_input_removed(dev.id);
  dev.there = 1;
  dev.slow = 300;
  dev.opens = 0;
  run(3.2);
  for (i = 0; i < 500 && nsaid < 2; i++) { run(0.05); SDL_Delay(1); }
  assert(dev.opens == 1 && nsaid == 2);
  assert(worst_ms < 100);
  start(1);                              /* and leaving while it opens is fine */
  dev.slow = 100;
  sound_input_removed(dev.id);
  run(3.2);
  puts("PASS test_retry_does_not_stall");
}

/* the mode to start in: listen, or bands while there's no input; one that
   was asked for, or picked with ^B, stays when an input turns up */
static void test_start_mode(void) {
  patch_t *listen = analysis_has_aubio() ? &p_listen : &p_bands;
  start(1);
  sound_start_default();
  assert(sound_patch == listen);

  start(0);
  sound_start_default();
  assert(sound_patch == &p_bands && !sound_present);
  run(10);
  assert(nsaid == 1 && heard_say("no sound input") == 1);
  dev.there = 1;
  run(4);
  assert(sound_present && sound_patch == listen);
  assert(nsaid == 2 && heard_say("found") == 1);

  start(0);
  sound_start_default();
  sound_cycle_patch();
  sound_cycle_patch();
  sound_cycle_patch();                   /* once round, or to classic */
  dev.there = 1;
  {
    patch_t *mode = sound_patch;
    run(5);
    assert(sound_present && sound_patch == mode);
  }

  start(0);
  sound_start_classic();
  sound_start_default();
  dev.there = 1;
  run(5);
  assert(sound_present && !sound_patch);
  puts("PASS test_start_mode");
}

/* -nosound: nothing is opened, now or later, and nothing said */
static void test_nosound(void) {
  nosound = 1;
  start(1);
  sound_start_default();
  assert(sound_patch == &p_bands);
  sound_start_listen();
  run(10);
  assert(!dev.opens && !nsaid && !sound_present);
  nosound = 0;
  puts("PASS test_nosound");
}

/* -sounddev NAME waits for that input, not just any */
static void test_named_input(void) {
  sdl_sound_device = "other";
  start(1);
  run(10);
  assert(!dev.opens && !sound_present);
  sdl_sound_device = "test in";
  run(4);
  assert(dev.opens == 1 && sound_present);
  sdl_sound_device = 0;
  puts("PASS test_named_input");
}

/* ^K and ^L: by hand they stay, but for a minute in auto mode; a look
   brings its own, and an old look leaves them as they are; auto mode starts
   them, but not over a word or a cut rotation */
static double effects_seen(double secs) {
  double t, on = 0;
  for (t = 0; t < secs; t += 0.05) {
    picture_effects(0.05);
    if (mirrors_get() || tunnel_get()) on += 0.05;
  }
  return on;
}
static void test_effects(void) {
  auto_mode = self_play_enabled = 0;
  assert(effects_seen(600) == 0);
  mirrors_next(); tunnel_next();
  assert(mirrors_get() == 3 && tunnel_get() == 1);
  effects_seen(300);
  assert(mirrors_get() == 3 && tunnel_get() == 1);
  auto_mode = self_play_enabled = 1;
  word_active = 1;                        /* so none start by themselves */
  effects_seen(70);
  assert(!mirrors_get() && !tunnel_get());
  effects_set(6, -1);
  assert(mirrors_get() == 6 && tunnel_get() == -1);
  effects_set(-1, -2);
  assert(mirrors_get() == 6 && tunnel_get() == -1);
  effects_seen(40);
  assert(!mirrors_get() && !tunnel_get());
  assert(effects_seen(900) == 0);
  word_active = 0; rot_active = 1;
  assert(effects_seen(900) == 0);
  rot_active = 0;
  assert(effects_seen(900) > 30);
  effects_set(0, 0);
  auto_mode = self_play_enabled = 0;
  puts("PASS effects");
}

int main(void) {
#ifdef FAKE_BTRACK
  test_piano();
  test_tap_expires();
  test_beats_counted_once();
  test_start_mode();
#else
  test_tap_bounce();
  test_tap_expires();
  test_tap_ends_at_rest();
  test_tap_without_input();
  test_tap_with_input_lost();
  test_warp_moves();
  test_piano();
  test_bass_flips();
  test_liquid_looks();
  test_motion_in_auto();
  test_vivid_colors();
  test_classic_is_plain();
  test_beats_counted_once();
  test_patch_name_kept();
  test_input_lost();
  test_input_not_lost();
  test_retry_does_not_stall();
  test_start_mode();
  test_nosound();
  test_named_input();
#endif
  exit_sound();
  test_effects();
  return 0;
}

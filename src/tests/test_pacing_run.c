/* A headless check of auto mode's pace in listen mode: the whole of bomb,
   with no screen and no sound device, listening to a file.  Not part of
   "make test": it runs in real time.

     PACE_MUSIC=song.raw make test-pacing

   PACE_MUSIC     raw 16-bit little-endian samples at 44.1 kHz; unset, the
                  check is skipped
   PACE_CHANNELS  its channels, 1 or 2 (default 2)
   PACE_SECS      how long to run (default 300)
   PACE_LIKES     a bomb-likes.txt to copy, so that auto mode breeds
   PACE_LOCK      1: with the view locked, as L does
   PACE_VIEW      a view's name: auto mode picks only this one
   PACE_CAMERA    1: auto mode has a camera, a made-up one
   PACE_WORDS     0: auto mode writes no words
   PACE_HURRY     such as 0.2: words and the camera come and go that much
                  sooner
   seed           bomb's own random seed

   It prints each change of view with its time, its cause and how long the
   last view had been up, and fails if a view outside rotations and
   chimeras was changed, or a word or camera started, before 20 s, if it
   stayed over 41 s, or was changed by anything but the pace.  A section
   must give acidlife1, whose palette is a pair, another pair.  bomb runs in a temporary directory with links to
   its data files, so it leaves no votes or looks behind.  It is linked
   without bomb's camera code, so the real camera can't open.

   -DPACE_BASE builds it against a bomb from before pace.c, to compare: it
   then only reports. */
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include "../defs.h"
#include "../bomb.h"
#include "../breed.h"
#include "../patch.h"
#include "../sdl_bomb.h"
#include "../glyphs.h"
#include "../views.h"
#include "../sound.h"
#ifdef PACE_BASE
enum { PACE_WORD, PACE_CAMERA, PACE_SHOWS };
#else
#include "../pace.h"
#endif


static char dir[PATH_MAX - 300];         /* room for a file's name */
static double run_secs = 300;
static int failures = 0, camera_there = 0;

/* the made-up camera: a bright bar that moves */
int camera_open(const char *match, char *name, int name_len,
                char *err, int err_len) {
  snprintf(name, name_len, "made up");
  snprintf(err, err_len, "none in this check");
  return camera_there;
}
int camera_grab(unsigned char *gray, int w, int h) {
  static int n = 0;
  int i;
  n++;
  for (i = 0; i < w * h; i++) gray[i] = (i % w + n) % w < w / 4 ? 220 : 30;
  return 1;
}
int camera_failed(char *err, int err_len) { return 0; }
void camera_close(void) {}

static double now(void) {
  struct timeval tv;
  gettimeofday(&tv, 0);
  return tv.tv_sec + tv.tv_usec / 1e6;
}

static void fail(double t, const char *what) {
  printf("%7.1f  FAIL: %s\n", t, what);
  failures++;
}

/* the temporary directory holds only links, the sound and what bomb wrote */
static void clean_up(void) {
  char path[PATH_MAX];
  struct dirent *e;
  DIR *d = opendir(dir);
  if (!d) return;
  while ((e = readdir(d))) {
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    unlink(path);
  }
  closedir(d);
  rmdir(dir);
}

static void die(const char *what) {
  perror(what);
  exit(1);
}

static void copy_file(const char *from, const char *to) {
  char buf[4096];
  size_t n;
  FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
  if (!in) die(from);
  if (!out) die(to);
  while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
  fclose(in);
  fclose(out);
}

/* bomb opens its input in mono */
static void mono_file(const char *from, const char *to, int channels) {
  unsigned char b[4];
  FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
  if (!in) die(from);
  if (!out) die(to);
  while (fread(b, 2 * channels, 1, in) == 1) {
    int v = (short) (b[0] | b[1] << 8);
    if (channels == 2) v = (v + (short) (b[2] | b[3] << 8)) / 2;
    b[0] = v & 255;
    b[1] = v >> 8 & 255;
    fwrite(b, 2, 1, out);
  }
  fclose(in);
  if (fclose(out)) die(to);
}

enum { C_TIMED, C_JUMP, C_ROTATION, C_GLYPH, C_CHIMERA, C_SECTION, C_START,
       C_OTHER, C_N };
static const char *cause_names[C_N] = {
  "timed", "jump", "rotation", "camera/word", "chimera turn", "section",
  "auto mode starting", "other"
};

static const char *holder(void) {
  return rot_active ? "rotation" : glyph_auto_showing()
       ? (camera_active ? "camera" : "word") : chimera_on ? "chimera" : 0;
}

/* each frame, once the frame's change of view (if any) is decided */
static void watch(void) {
  static double t0 = 0, since = 0, lo = 1e9, hi = 0, heard = 0;
  static int view = -1, bred = 0, sections = 0, was_auto = 0, frame0 = 0;
  static int counts[C_N], breeds = 0, changes = 0, last_buf = 0, jumps = 0;
  static const char *held = 0;
  static cmap_t colors;
  static int waiting[PACE_SHOWS], shows[PACE_SHOWS];
  static double wait[PACE_SHOWS], longest[PACE_SHOWS];
  const char *h = holder();
  int showing = held && (!strcmp(held, "word") || !strcmp(held, "camera"));
  double t, up;
  int why = 0, cause = -1, i;
  if (!t0) {
    t0 = now();
    view = rule.rule;
    frame0 = frame;
    last_buf = sound_buf_last;
    timer = 10;                 /* auto mode soon, as Q does */
  }
  t = now() - t0;
  heard += (sound_buf_last - last_buf + 0x10000) % 0x10000 / 44100.0;
  last_buf = sound_buf_last;
#ifndef PACE_BASE
  why = pace_st.last;
  pace_st.last = PACE_NONE;
  if (pace_jump) {
    jumps++;
    printf("%7.1f  (the loudness jumps)\n", t);
  }
#endif
  up = t - since;
  if (rule.rule != view || why) {
#ifndef PACE_BASE
    if (why) cause = why == PACE_JUMP ? C_JUMP : C_TIMED;
#endif
    if (cause < 0)
      cause = rot_active || (held && !strcmp(held, "rotation")) ? C_ROTATION
            : glyph_auto_showing() || (held && strcmp(held, "chimera"))
              ? C_GLYPH
            : held ? C_CHIMERA
            : !was_auto ? C_START
            : bomb_section_count != sections ? C_SECTION : C_OTHER;
    counts[cause]++;
    changes++;
    if (cause == C_GLYPH && camera_active) fail(t, "the camera changed the view");
    printf("%7.1f  %-10s -> %-10s %s", t, views[view].name,
           views[rule.rule].name, cause_names[cause]);
    if (look_bred && look_bred != bred &&
        cause != C_ROTATION && cause != C_CHIMERA) {
      printf(", bred (%s)", breed_kind_label(look_bred));
      breeds++;
    }
    if (!held) printf(", after %.1f s", up);
    printf("\n");
#ifndef PACE_BASE
    if (why) {
      if (held) fail(t, "changed while something else had the view");
      if (rule.rule == view && !rule_lock && rule_mask != 1 << view)
        fail(t, "the same view again");
      if (rule.rule != view && rule_lock) fail(t, "left a locked view");
      if (sdl_blend_next != (why == PACE_JUMP ? PACE_JUMP_MELT : 1))
        fail(t, "the wrong melt");
      if (up < 20 - 0.1) fail(t, "changed before 20 s");
    }
    if (cause == C_SECTION || cause == C_OTHER)
      fail(t, "not a change of the pace's");
#endif
  }
  if (glyph_auto_showing() && !showing) {
    i = camera_active ? PACE_CAMERA : PACE_WORD;
    shows[i]++;
    if (rule_lock) fail(t, "a word or camera in a locked view");
    if (camera_active) {
      if (view_is(rule.rule, V_LOSES_CAM)) fail(t, "the camera where it can't be seen");
      if (rule.rule != view) fail(t, "the camera changed the view");
    } else {
      if (view_is(rule.rule, V_LOSES_WORDS)) fail(t, "a word where it can't be read");
      if (rule.rule != view) fail(t, "a word changed the view");
    }
#ifndef PACE_BASE
    if (held) fail(t, "a word or camera while something else had the view");
    else if (up < 20 - 0.1) fail(t, "a word or camera before 20 s");
    if (waiting[i]) {
      double w = now() - wait[i];
      printf("%7.1f  (the %s waited %.1f s)\n", t, i ? "camera" : "word", w);
      if (w > longest[i]) longest[i] = w;
    }
#endif
  }
#ifndef PACE_BASE
  for (i = 0; i < PACE_SHOWS; i++) {
    waiting[i] = pace_st.waiting[i];
    wait[i] = pace_st.wait[i];
  }
  if (bomb_section_count != sections && auto_mode && !chimera_on &&
      rule.rule == rule_acidlife1 && view == rule_acidlife1 && cause < 0) {
    printf("%7.1f  acidlife1's colors: %d %d -> %d %d\n", t,
           colors.index, colors.index2, cmap.index, cmap.index2);
    if (colors.cmap == cmap.cmap && colors.index == cmap.index &&
        colors.index2 == cmap.index2)
      fail(t, "a section left acidlife1's palette as it was");
  }
#endif
  colors = cmap;
  /* views up in auto mode with nothing holding them, until a change, a word
     or the camera; not a rotation */
  if (was_auto && !held && (glyph_auto_showing() ||
      (cause >= 0 && cause != C_ROTATION && cause != C_START))) {
    if (up < lo) lo = up;
    if (up > hi) hi = up;
  }
  if (h != held && (!h || !held || strcmp(h, held))) {
    if (held) printf("%7.1f  %s ends\n", t, held);
    if (h) {
      printf("%7.1f  %s starts", t, h);
      if (!held && was_auto && cause < 0) printf(", after %.1f s", up);
      printf("\n");
    }
  }
#ifndef PACE_BASE
  if (was_auto && !held && up > 41 && (cause >= 0 || h ||
                                         t >= run_secs))
    fail(t, "a view stayed over 41 s");
#endif
  if (auto_mode && !was_auto) printf("%7.1f  auto mode starts\n", t);
  if (cause >= 0 || h || held || !was_auto) since = t;
  if (bomb_section_count != sections)
    printf("%7.1f  (a section)\n", t);
  view = rule.rule;
  bred = look_bred;
  held = h;
  sections = bomb_section_count;
  was_auto = auto_mode;
  if (t < run_secs) {
    fflush(stdout);
    return;
  }
  printf("\n%.0f s, %.1f s of sound heard, %.0f frames/s\n", t, heard,
         (frame - frame0) / t);
  printf("%d changes of view:", changes);
  for (i = 0; i < C_N; i++)
    if (counts[i]) printf(" %s %d;", cause_names[i], counts[i]);
  printf(" bred %d\n", breeds);
  printf("%d sections, %d jumps in loudness\n", sections, jumps);
  printf("%d words, longest overdue %.1f s; camera %d times, %.1f s\n",
         shows[PACE_WORD], longest[PACE_WORD],
         shows[PACE_CAMERA], longest[PACE_CAMERA]);
  if (hi > 0)
    printf("outside rotations and chimeras: shortest %.1f s, "
           "longest %.1f s\n", lo, hi);
#ifndef PACE_BASE
  if (!counts[C_TIMED] && !counts[C_JUMP] && run_secs > 120)
    fail(t, "the pace never changed the view");
  printf(failures ? "FAIL test_pacing_run (%d)\n" : "PASS test_pacing_run\n",
         failures);
#endif
  exit(failures != 0);
}

/* before bomb's main: it must not see the real screen, sound or files */
__attribute__((constructor)) static void set_up(void) {
  static const char *data[] = { "cmap-data", "seq-data", "flame-data",
                                "title.gif", "suck", "manual.txt" };
  const char *music = getenv("PACE_MUSIC"), *likes = getenv("PACE_LIKES");
  const char *channels = getenv("PACE_CHANNELS"), *secs = getenv("PACE_SECS");
  char from[PATH_MAX], to[PATH_MAX], cwd[PATH_MAX];
  const char *tmp = getenv("TMPDIR");
  int i;
  if (!music || !*music) {
    printf("SKIP test_pacing_run: PACE_MUSIC is not set\n");
    exit(0);
  }
  if (!analysis_has_aubio()) {
    printf("SKIP test_pacing_run: listen mode needs aubio\n");
    exit(0);
  }
  if (secs) run_secs = atof(secs);
  if (access("cmap-data", R_OK)) die("run it from src: cmap-data");
  if (!getcwd(cwd, sizeof cwd)) die("getcwd");
  snprintf(dir, sizeof dir, "%s/bomb-pacing-XXXXXX", tmp && *tmp ? tmp : "/tmp");
  if (!mkdtemp(dir)) die(dir);
  atexit(clean_up);
  snprintf(to, sizeof to, "%s/sound", dir);
  mono_file(music, to, channels && atoi(channels) == 1 ? 1 : 2);
  setenv("SDL_DISKAUDIOFILEIN", to, 1);
  setenv("SDL_DISKAUDIOFILE", "/dev/null", 1);
  setenv("SDL_AUDIODRIVER", "disk", 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  setenv("BOMB_TEST", "1", 1);
  if (likes) {
    snprintf(to, sizeof to, "%s/bomb-likes.txt", dir);
    copy_file(likes, to);
  }
  for (i = 0; i < (int) (sizeof data / sizeof *data); i++) {
    snprintf(from, sizeof from, "%s/%s", cwd, data[i]);
    snprintf(to, sizeof to, "%s/%s", dir, data[i]);
    if (symlink(from, to)) die(to);
  }
  if (chdir(dir)) die(dir);
  if (getenv("PACE_LOCK") && atoi(getenv("PACE_LOCK")))
    rule_lock = distrib_rule_lock;
  if (getenv("PACE_CAMERA")) camera_there = atoi(getenv("PACE_CAMERA"));
  glyph_auto_camera = camera_there;
  if (getenv("PACE_WORDS")) glyph_auto_words = atoi(getenv("PACE_WORDS"));
  if (getenv("PACE_HURRY")) glyph_auto_scale = atof(getenv("PACE_HURRY"));
  for (i = 0; getenv("PACE_VIEW") && i < PATCH_VIEWS; i++)
    if (!strcmp(views[i].name, getenv("PACE_VIEW"))) rule_mask = 1 << i;
  sound_start_listen();
  rot_test_hook = watch;
}

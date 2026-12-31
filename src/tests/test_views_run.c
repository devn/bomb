/* Does bomb still draw exactly the same?  For changes to the code that
   should change nothing on screen:

     make views-save       before: runs every view and notes its pictures
     make views-check      after: runs them again, and says what differs

   Each run is the whole of bomb with no screen or sound device, on a
   made-up clock (each frame is 1/60 s, however long it takes) and made-up
   music, from a fixed seed: the same code draws the same pictures.  Three
   things are summed up, each second: the view's own picture, the palette,
   and all that is sent to the graphics chip to draw the window (textures,
   triangles, how they blend).  Drawing that too, in software, takes many
   times as long, and is only needed when the way it is sent changes.

   The sums are only good for the machine and the build they were made on:
   sines and the like differ in the last place elsewhere.

   VIEWS_ONLY     only the runs whose names start with this
   VIEWS_PIXELS   1: draw the window and sum up its pixels, 10 times a second
   VIEWS_PICTURES a directory, for one picture (.bmp) a second of each run
                  (it draws the window too)
   VIEWS_JOBS     how many runs at a time (default: one per processor) */
#define _GNU_SOURCE
#include <SDL.h>
#include <dirent.h>
#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include "../defs.h"
#include "../bomb.h"
#include "../breed.h"
#include "../patch.h"
#include "../sdl_bomb.h"

#define HZ 60

extern rule_t rule;
extern cmap_t cmap;
extern image8_t fb;
extern int rule_mask, auto_mode, rot_active, chimera_on, symbiote_on;
extern int word_active, camera_active, cut_enter_one_in, sdl_smooth, glyph_auto_camera;
extern double timer;
extern void (*rot_test_hook)(void);
void sdl_push_key(int k);
void bomb_current_look(look_t *l);
int bomb_breed_held(int hold_view);
void warp_style_set(int s);
void scope_set(int s);
void motion_set(int on);
void vivid_set(int on);
void effects_set(int folds, int tunnel);
void glyph_set_word(const char *text);
void glyph_next_moving(void);
void glyph_toggle_camera(void);
const char *glyph_moving_name(void);
const char *paint_next(void);

/* ---- the runs --------------------------------------------------------- */

typedef struct {
  char name[40];
  int secs, seed, view;        /* view -1: any */
  const char *what;            /* what to switch on, or 0 */
  int n;
  const char *env, *value;     /* one of bomb's switches for checks */
} run_t;
static run_t runs[200];
static int nruns = 0;

static void add(const char *name, int secs, int seed, int view,
                const char *what, int n, const char *env, const char *value) {
  run_t *r = &runs[nruns++];
  snprintf(r->name, sizeof r->name, "%s", name);
  r->secs = secs; r->seed = seed; r->view = view;
  r->what = what; r->n = n; r->env = env; r->value = value;
}

static void list_runs(void) {
  static const int on[] = { rule_rug, rule_wave, rule_garden };
  static const struct { const char *what; int n; } effects[] = {
    { "warp", 4 }, { "shape", 4 }, { "motion", 1 }, { "vivid", 1 },
    { "mirrors", 2 }, { "tunnel", 2 }, { "paint", 3 }, { "word", 1 },
    { "camera", 1 },    { "pixels", 1 } };
  static const char *kinds[] = { "same", "graft", "chimera", "symbiote" };
  static const char *cues[] = { "beat", "beat2", "note", "phrase" };
  char name[40];
  int i, k, n;
  for (i = 0; i < PATCH_VIEWS; i++)
    for (k = 1; k <= 2; k++) {
      snprintf(name, sizeof name, "view %s %d", patch_view_names[i], k);
      add(name, 10, k, i, "again", 0, 0, 0);
    }
  for (k = 0; k < 3; k++) {
    snprintf(name, sizeof name, "plain on %s", patch_view_names[on[k]]);
    add(name, 7, 3, on[k], "plain", 0, 0, 0);
  }
  for (i = 0; i < (int) (sizeof effects / sizeof *effects); i++)
    for (n = 1; n <= effects[i].n; n++)
      for (k = 0; k < 3; k++) {
        snprintf(name, sizeof name, "%s %d on %s", effects[i].what, n,
                 patch_view_names[on[k]]);
        add(name, 7, 3, on[k], effects[i].what, n, 0, 0);
      }
  add("moving pictures on rug", 40, 3, rule_rug, "moving", 0, 0, 0);
  add("classic sound", 10, 3, rule_rug, "classic", 0, 0, 0);
  add("bands sound", 10, 3, rule_rug, "bands", 0, 0, 0);
  add("no sound", 10, 3, rule_rug, "nosound", 0, 0, 0);
  for (i = 0; i < 4; i++) {
    snprintf(name, sizeof name, "keys, organ %d", i + 1);
    add(name, 45, 4 + i, -1, "keys", i, 0, 0);
    snprintf(name, sizeof name, "bred %s", kinds[i]);
    add(name, 45, 4 + i, -1, "bred", 0, "BREED_KIND", kinds[i]);
    snprintf(name, sizeof name, "cuts %s", cues[i]);
    add(name, 75, 4 + i, -1, "cuts", 0, "CUT_CUE", cues[i]);
    snprintf(name, sizeof name, "auto %d", i + 1);
    add(name, 90, 10 + i, -1, "auto", 0, 0, 0);
  }
}

/* ---- the clock: it moves only when a picture is shown ------------------ */

static long shown = 0;
static double clock_now(void) { return 1000 + shown / (double) HZ; }

Uint32 SDL_GetTicks(void) { return (Uint32) (clock_now() * 1000); }
Uint64 SDL_GetPerformanceCounter(void) { return (Uint64) (clock_now() * 1e6); }
Uint64 SDL_GetPerformanceFrequency(void) { return 1000000; }
void SDL_Delay(Uint32 ms) {}
int usleep(useconds_t us) { return 0; }
time_t time(time_t *t) {
  time_t now = 1000000000 + (time_t) clock_now();
  if (t) *t = now;
  return now;
}
int gettimeofday(struct timeval *__restrict tv, void *__restrict tz) {
  tv->tv_sec = time(0);
  tv->tv_usec = (int) ((clock_now() - (long) clock_now()) * 1e6);
  return 0;
}

/* ---- the sound input --------------------------------------------------- */

static SDL_AudioSpec input;
static int opened = 0, playing = 0, silent = 0;

int SDL_InitSubSystem(Uint32 flags) { return 0; }
int SDL_GetNumAudioDevices(int capture) { return !silent; }
const char *SDL_GetAudioDeviceName(int i, int capture) { return "made up"; }
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *name, int capture,
    const SDL_AudioSpec *want, SDL_AudioSpec *have, int changes) {
  if (silent) return SDL_SetError("none"), 0;
  input = *want;
  if (have) *have = *want;
  opened = 1;
  return 2;
}
void SDL_CloseAudioDevice(SDL_AudioDeviceID id) { opened = 0; }
void SDL_PauseAudioDevice(SDL_AudioDeviceID id, int pause) { playing = !pause; }
void SDL_LockAudioDevice(SDL_AudioDeviceID id) {}
void SDL_UnlockAudioDevice(SDL_AudioDeviceID id) {}

/* 120 beats a minute: 8 beats of a quiet tune, 24 with kick, hats and bass
   too, and so on; from 32 s 32 quiet and 32 loud ones, for the cuts; a rest
   of 4 beats every 128 */
static double music(long k) {
  static const int tune[8] = { 0, 3, 7, 10, 12, 10, 7, 3 };
  static unsigned noise = 1;
  double t = k / 44100.0, beat = t * 2, in = fmod(beat, 1) / 2, v;
  double in8 = fmod(beat * 2, 1) / 4;
  int b = (int) beat, full = b < 64 ? b % 32 >= 8 : b % 64 >= 32;
  double hz = 330 * pow(2, tune[(int) (beat * 2) % 8] / 12.0);
  noise = noise * 1103515245u + 12345u;
  if (b % 128 >= 124) return 0;
  v = (full ? 0.15 : 0.07) * exp(-in8 * 8) * sin(2 * M_PI * hz * t);
  if (full) {
    v += 0.6 * exp(-in * 14) * sin(2 * M_PI * (50 * in + 3 * (1 - exp(-in * 40))));
    v += 0.12 * sin(2 * M_PI * 55 * (b / 8 % 2 ? 1.5 : 1) * t);
    v += 0.1 * exp(-in8 * 60) * ((noise >> 16 & 0x7fff) / 16384.0 - 1);
  }
  return v;
}

static void hear(void) {
  static long k = 0;
  static double due = 0;
  short b[256];
  int i;
  if (!opened || !playing || !input.callback) return;
  for (due += 44100.0 / HZ; due >= 256; due -= 256) {
    for (i = 0; i < 256; i++) b[i] = (short) (25000 * music(k++));
    input.callback(input.userdata, (Uint8 *) b, sizeof b);
  }
}

/* ---- the camera: a bright bar that moves ------------------------------- */

int camera_open(const char *match, char *name, int name_len,
                char *err, int err_len) {
  snprintf(name, name_len, "made up");
  return 1;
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

/* ---- in a run ---------------------------------------------------------- */

static run_t me;
static FILE *sums;
static char dir[PATH_MAX - 300];         /* room for a file's name */
static const char *pictures;
static unsigned long long h_view = 0, h_colors = 0, h_window = 0,
                          h_pixels = 0;

static void mix(unsigned long long *h, const void *data, size_t n) {
  const unsigned char *p = data;
  unsigned long long w;
  for (; n >= 8; n -= 8, p += 8) {
    memcpy(&w, p, 8);
    *h = (*h ^ w) * 1099511628211ull;
    *h ^= *h >> 29;
  }
  while (n--) *h = (*h ^ *p++) * 1099511628211ull;
}

/* what bomb asks SDL to draw: summed up, and with VIEWS_PIXELS drawn too */
static int pixels = 0;

static void mix_int(int v) { mix(&h_window, &v, sizeof v); }
static void mix_rect(const void *r) {          /* SDL_Rect and SDL_FRect */
  mix_int(r != 0);
  if (r) mix(&h_window, r, 4 * sizeof(int));
}
/* a texture's number: its address differs from run to run */
static void mix_texture(SDL_Texture *t) {
  static SDL_Texture *known[64];
  int i;
  for (i = 0; t && i < 63 && known[i] && known[i] != t; i++);
  if (t) known[i] = t;
  mix_int(t ? i : -1);
}
static void *real(const char *name) {
  void *f = dlsym(RTLD_NEXT, name);
  if (!f) { fprintf(stderr, "SDL has no %s\n", name); exit(1); }
  return f;
}
#define DRAW(name, types, args) { \
  static int (*f) types = 0; \
  if (!pixels) return 0; \
  if (!f) f = (int (*) types) real(#name); \
  return f args; }

/* bomb leaves out the mirrors, the tunnel and the picture's motion where SDL
   draws in software, as it does here */
int SDL_GetRendererInfo(SDL_Renderer *r, SDL_RendererInfo *info) {
  static int (*f)(SDL_Renderer *, SDL_RendererInfo *) = 0;
  int bad;
  if (!f) f = (int (*)(SDL_Renderer *, SDL_RendererInfo *)) real("SDL_GetRendererInfo");
  bad = f(r, info);
  if (!bad) info->flags |= SDL_RENDERER_ACCELERATED;
  return bad;
}

int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *p, int pitch) {
  int w, h, y;
  Uint32 format;
  SDL_QueryTexture(t, &format, 0, &w, &h);
  if (r) { w = r->w; h = r->h; }
  mix_int(1); mix_texture(t); mix_rect(r);
  for (y = 0; y < h; y++)
    mix(&h_window, (const char *) p + y * pitch, w * SDL_BYTESPERPIXEL(format));
  DRAW(SDL_UpdateTexture, (SDL_Texture *, const SDL_Rect *, const void *, int),
       (t, r, p, pitch))
}
int SDL_RenderClear(SDL_Renderer *r) {
  mix_int(2);
  DRAW(SDL_RenderClear, (SDL_Renderer *), (r))
}
int SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *from,
                   const SDL_Rect *to) {
  mix_int(3); mix_texture(t); mix_rect(from); mix_rect(to);
  DRAW(SDL_RenderCopy, (SDL_Renderer *, SDL_Texture *, const SDL_Rect *,
                        const SDL_Rect *), (r, t, from, to))
}
int SDL_RenderCopyExF(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *from,
                      const SDL_FRect *to, const double angle,
                      const SDL_FPoint *center, const SDL_RendererFlip flip) {
  mix_int(4); mix_texture(t); mix_rect(from); mix_rect(to);
  mix(&h_window, &angle, sizeof angle); mix_int(flip);
  mix_int(center != 0);
  if (center) mix(&h_window, center, sizeof *center);
  DRAW(SDL_RenderCopyExF, (SDL_Renderer *, SDL_Texture *, const SDL_Rect *,
       const SDL_FRect *, const double, const SDL_FPoint *,
       const SDL_RendererFlip), (r, t, from, to, angle, center, flip))
}
int SDL_RenderGeometry(SDL_Renderer *r, SDL_Texture *t, const SDL_Vertex *v,
                       int nv, const int *ix, int ni) {
  mix_int(5); mix_texture(t); mix_int(nv); mix_int(ni);
  mix(&h_window, v, nv * sizeof *v);
  if (ix) mix(&h_window, ix, ni * sizeof *ix);
  DRAW(SDL_RenderGeometry, (SDL_Renderer *, SDL_Texture *, const SDL_Vertex *,
       int, const int *, int), (r, t, v, nv, ix, ni))
}
int SDL_SetRenderTarget(SDL_Renderer *r, SDL_Texture *t) {
  mix_int(6); mix_texture(t);
  DRAW(SDL_SetRenderTarget, (SDL_Renderer *, SDL_Texture *), (r, t))
}
int SDL_RenderSetScale(SDL_Renderer *r, float x, float y) {
  mix_int(7); mix(&h_window, &x, sizeof x); mix(&h_window, &y, sizeof y);
  DRAW(SDL_RenderSetScale, (SDL_Renderer *, float, float), (r, x, y))
}
int SDL_SetTextureAlphaMod(SDL_Texture *t, Uint8 a) {
  mix_int(8); mix_texture(t); mix_int(a);
  DRAW(SDL_SetTextureAlphaMod, (SDL_Texture *, Uint8), (t, a))
}
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode m) {
  mix_int(9); mix_texture(t); mix_int(m);
  DRAW(SDL_SetTextureBlendMode, (SDL_Texture *, SDL_BlendMode), (t, m))
}

/* the temporary directory holds only links and what bomb wrote */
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

static void save_picture(const unsigned char *rgb, int w, int h, int sec) {
  char path[PATH_MAX], *p;
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom((void *) rgb, w, h, 32,
                                         w * 4, SDL_PIXELFORMAT_ARGB8888);
  snprintf(path, sizeof path, "%s/%s-%02d.bmp", pictures, me.name, sec);
  for (p = path + strlen(pictures) + 1; *p; p++)
    if (*p == ' ' || *p == ',') *p = '_';
  if (!s || SDL_SaveBMP(s, path)) fprintf(stderr, "%s: %s\n", path, SDL_GetError());
  SDL_FreeSurface(s);
}

/* each picture, instead of showing it */
void SDL_RenderPresent(SDL_Renderer *r) {
  static unsigned char rgb[1280 * 800 * 4];
  extern int current_cmap[256 * 3];
  int w, h, y;
  for (y = 0; y < fb.height; y++) mix(&h_view, fb.p + y * fb.stride, fb.width);
  mix(&h_colors, current_cmap, sizeof current_cmap);
  if (pixels && shown % 6 == 5) {                  /* reading it back is slow */
    if (SDL_GetRendererOutputSize(r, &w, &h) || w * h * 4 > (int) sizeof rgb ||
        SDL_RenderReadPixels(r, 0, SDL_PIXELFORMAT_ARGB8888, rgb, w * 4)) {
      fprintf(stderr, "can't read the window: %s\n", SDL_GetError());
      exit(1);
    }
    h_window = h_pixels;
    mix(&h_window, rgb, w * h * 4);
    h_pixels = h_window;
  }
  shown++;
  if (shown % HZ == 0) {
    if (pixels) h_window = h_pixels;
    fprintf(sums, "%s|%ld|%016llx|%016llx|%016llx\n", me.name, shown / HZ,
            h_view, h_colors, h_window);
    h_view = h_colors = h_window = h_pixels = 0;
    if (pictures) save_picture(rgb, w, h, (int) (shown / HZ));
  }
  if (shown == (long) me.secs * HZ) exit(fclose(sums) != 0);
  hear();
}

static int doing(const char *what) { return me.what && !strcmp(me.what, what); }

/* looks to breed from, as if they had been voted up */
static void like_some(void) {
  static const int likes[] = { rule_rug, rule_wave, rule_garden, rule_rd,
                               rule_acidlife1, rule_iris };
  look_t l;
  int i;
  for (i = 0; i < 6; i++) {
    bomb_current_look(&l);
    l.rule.rule = likes[i];
    l.cmap.index = 7 * i + 1;
    l.warp = i % 5;
    breed_like(&l);
  }
}

/* each frame, where bomb is ready for a change */
static void conduct(void) {
  static int f = -1, seen = 0;
  int i;
  f++;
  if (!f && doing("cuts")) cut_enter_one_in = 1;
  if (!f && (doing("auto") || doing("cuts"))) {
    like_some();
    timer = 10;                          /* as Q does */
  }
  if (!f && doing("bred")) like_some();
  if (!f && !doing("auto") && !doing("cuts")) timer = 1e9;
  if (doing("again") && f == 5 * HZ) sdl_push_key(' ');
  if (doing("bred") && f % (15 * HZ) == HZ) bomb_breed_held(0);
  if (doing("moving") && f % (5 * HZ) == HZ) glyph_next_moving();
  if (doing("keys")) {
    /* every key that types something, in one of the four organs */
    if (!f) sdl_push_key('1' + me.n);
    else if (f % 24 == 0 && ' ' + f / 24 < 127) {
      int k = ' ' + f / 24;
      if (k < '1' || k > '4') sdl_push_key(k);
    }
  }
  if (f == HZ) {
    if (doing("warp")) warp_style_set(me.n == 2 ? 0 : me.n);  /* 2 is usual */
    if (doing("shape")) scope_set(me.n);
    if (doing("motion")) motion_set(1);
    if (doing("vivid")) vivid_set(1);
    if (doing("mirrors")) effects_set(me.n == 1 ? 3 : 8, -2);
    if (doing("tunnel")) effects_set(-1, me.n == 1 ? 1 : -1);
    if (doing("paint")) for (i = 0; i < me.n; i++) paint_next();
    if (doing("word")) glyph_set_word("bomb");
    if (doing("camera")) glyph_toggle_camera();
  }
  /* what the run came across, for a look at what the check covers */
  i = (rot_active ? 1 : 0) | (chimera_on ? 2 : 0) | (symbiote_on ? 4 : 0) |
      (word_active ? 8 : 0) | (*glyph_moving_name() ? 16 : 0) | (camera_active ? 32 : 0);
  if (i & ~seen) {
    static const char *names[] = { "cuts", "chimera", "symbiote", "word", "moving", "camera" };
    int k;
    for (k = 0; k < 6; k++) if ((i & ~seen) >> k & 1)
      fprintf(sums, "#%s: %s at %d s\n", me.name, names[k], f / HZ);
    seen |= i;
  }
}

static void die(const char *what) {
  perror(what);
  exit(1);
}

/* 1: the window is drawn, too, and its pixels are summed up */
static int draws(void) {
  const char *p = getenv("VIEWS_PIXELS");
  return getenv("VIEWS_PICTURES") || (p && atoi(p));
}

/* the rest of set_up() for one run, before bomb's main */
static void set_up_run(int which, const char *to) {
  static const char *data[] = { "cmap-data", "seq-data", "flame-data",
                                "title.gif", "suck", "manual.txt" };
  char from[PATH_MAX], link[PATH_MAX], cwd[PATH_MAX], seed[20];
  const char *tmp = getenv("TMPDIR");
  int i;
  me = runs[which];
  if (!(sums = fopen(to, "w"))) die(to);
  pictures = getenv("VIEWS_PICTURES");
  pixels = draws();
  if (!getcwd(cwd, sizeof cwd)) die("getcwd");
  snprintf(dir, sizeof dir, "%s/bomb-views-XXXXXX", tmp && *tmp ? tmp : "/tmp");
  if (!mkdtemp(dir)) die(dir);
  atexit(clean_up);
  for (i = 0; i < (int) (sizeof data / sizeof *data); i++) {
    snprintf(from, sizeof from, "%s/%s", cwd, data[i]);
    snprintf(link, sizeof link, "%s/%s", dir, data[i]);
    if (symlink(from, link)) die(link);
  }
  if (chdir(dir)) die(dir);
  snprintf(seed, sizeof seed, "%d", me.seed);
  setenv("seed", seed, 1);
  setenv("SDL_VIDEODRIVER", "dummy", 1);
  setenv("SDL_RENDER_DRIVER", "software", 1);
  setenv("SDL_AUDIODRIVER", "dummy", 1);
  setenv("BOMB_TEST", "1", 1);
  if (me.env) setenv(me.env, me.value, 1);
  if (me.view >= 0) rule_mask = 1 << me.view;
  glyph_auto_camera = 0;
  if (doing("pixels")) sdl_smooth = 0;
  if (doing("nosound")) silent = 1;
  else if (doing("classic")) sound_start_classic();
  else if (doing("bands")) sound_start_bands();
  else sound_start_listen();
  rot_test_hook = conduct;
}

/* ---- all of them ------------------------------------------------------- */

static FILE *need(const char *path, const char *mode) {
  FILE *f = fopen(path, mode);
  if (!f) die(path);
  return f;
}

/* one sum of all of a run's, from its file */
static unsigned long long whole_sum(const char *dir, int run) {
  char path[PATH_MAX], line[300], *p;
  unsigned long long h = 0;
  FILE *f;
  snprintf(path, sizeof path, "%s/%d", dir, run);
  if (!(f = fopen(path, "r"))) return 0;
  while (fgets(line, sizeof line, f))
    if (*line != '#' && (p = strchr(line, '|'))) mix(&h, p, strlen(p));
  fclose(f);
  return h;
}

/* an effect that never came on would leave its code unchecked: 1 if a run
   is just like the plain view's */
static int looks_plain(const char *dir, int run) {
  int i;
  const char *on = strstr(runs[run].name, " on ");
  if (!on || !strcmp(runs[run].what, "plain")) return 0;
  for (i = 0; i < nruns; i++)
    if (!strcmp(runs[i].what, "plain") && runs[i].view == runs[run].view &&
        whole_sum(dir, i) == whole_sum(dir, run)) {
      printf("NOTHING SHOWN %s: it looks like the plain view\n", runs[run].name);
      return 1;
    }
  return 0;
}

/* what is different in a run, in words; 1 if anything is */
static int differs(const char *name, FILE *was, FILE *is) {
  char a[300], b[300], *x[5], *y[5], *p;
  static const char *what[] = { "the view's picture", "the palette",
                                "the window" };
  int i, any = 0, n = 0, found = 0;
  rewind(was);
  while (fgets(a, sizeof a, was)) {
    if (*a == '#' || strncmp(a, name, strlen(name)) || a[strlen(name)] != '|')
      continue;
    found = 1;
    do if (!fgets(b, sizeof b, is)) { printf("DIFFERS %s: it ended early\n", name); return 1; }
    while (*b == '#');
    if (!strcmp(a, b)) continue;
    for (i = 0, p = a; i < 5; i++) x[i] = strsep(&p, "|\n");
    for (i = 0, p = b; i < 5; i++) y[i] = strsep(&p, "|\n");
    if (!any++) {
      printf("DIFFERS %s: from second %s,", name, x[1]);
      for (i = 0; i < 3; i++)
        if (strcmp(x[2 + i], y[2 + i])) printf("%s %s", n++ ? " and" : "", what[i]);
      printf("\n");
    }
  }
  if (!found) { printf("NEW %s: it wasn't in the save\n", name); return 1; }
  return any != 0;
}

/* each run in a process of its own, several at a time */
static int run_all(const char *self, const char *save, const char *against) {
  char tmp[] = "/tmp/bomb-views-XXXXXX", path[100], line[300], part[100];
  const char *only = getenv("VIEWS_ONLY"), *jobs = getenv("VIEWS_JOBS");
  int max = jobs ? atoi(jobs) : (int) sysconf(_SC_NPROCESSORS_ONLN);
  int next = 0, up = 0, i, st, bad = 0, did = 0;
  static pid_t pid[200];
  static int ok[200];
  FILE *out = 0, *old = against ? need(against, "r") : 0, *f;
  pid_t p;
  if (max < 1) max = 1;
  if (old && (!fgets(line, sizeof line, old) ||
              strcmp(line, draws() ? "#pixels\n" : "#calls\n"))) {
    printf("%s was saved %s VIEWS_PIXELS; use the same now\n", against,
           draws() ? "without" : "with");
    return 1;
  }
  if (!mkdtemp(tmp)) die(tmp);
  for (;;) {
    while (next < nruns && up < max) {
      i = next++;
      if (only && strncmp(runs[i].name, only, strlen(only))) continue;
      if (!(p = fork())) {
        int log;
        snprintf(path, sizeof path, "%s/%d", tmp, i);
        snprintf(line, sizeof line, "%d %s", i, path);
        setenv("VIEWS_RUN", line, 1);
        snprintf(path, sizeof path, "%s/%d.log", tmp, i);
        log = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        dup2(log, 1); dup2(log, 2);
        execl(self, self, (char *) 0);
        _exit(127);
      }
      if (p < 0) die("fork");
      pid[i] = p; up++;
    }
    if (!up) break;
    p = wait(&st);
    for (i = 0; i < nruns; i++) if (pid[i] == p) {
      up--;
      ok[i] = WIFEXITED(st) && !WEXITSTATUS(st);
    }
  }
  if (save) {
    snprintf(part, sizeof part, "%.90s.part", save);
    out = need(part, "w");
    fprintf(out, "#%s\n", draws() ? "pixels" : "calls");
  }
  for (i = 0; i < nruns; i++)
    if (pid[i] && ok[i] && looks_plain(tmp, i)) bad++;
  for (i = 0; i < nruns; i++) {
    if (!pid[i]) continue;
    did++;
    snprintf(path, sizeof path, "%s/%d.log", tmp, i);
    if (!ok[i]) {
      printf("FAILED %s: bomb said\n", runs[i].name);
      f = need(path, "r");
      while (fgets(line, sizeof line, f)) printf("    %s", line);
      fclose(f);
    }
    unlink(path);
    snprintf(path, sizeof path, "%s/%d", tmp, i);
    if (ok[i]) {
      f = need(path, "r");
      while (out && fgets(line, sizeof line, f)) fputs(line, out);
      if (old && differs(runs[i].name, old, f)) bad++;
      fclose(f);
    } else bad++;
    unlink(path);
  }
  rmdir(tmp);
  if (!did) { printf("no run is called %s...\n", only ? only : ""); return 1; }
  if (out && (fclose(out) || bad || rename(part, save))) {
    printf("not saved\n");
    return 1;
  }
  if (save) printf("saved %d runs in %s\n", did, save);
  else if (bad) printf("FAIL test_views_run: %d of %d runs\n", bad, did);
  else printf("PASS test_views_run: all %d runs are the same\n", did);
  return bad != 0;
}

/* before bomb's main: it must not see the real screen, sound or files.
   save FILE or check FILE */
__attribute__((constructor)) static void set_up(int argc, char **argv) {
  char *one = getenv("VIEWS_RUN"), *to;
  list_runs();
  if (one) {
    int which = (int) strtol(one, &to, 10);
    set_up_run(which, to + 1);
    return;
  }
  if (access("cmap-data", R_OK)) die("run it from src: cmap-data");
  if (!analysis_has_aubio()) {
    printf("SKIP test_views_run: listen mode needs aubio\n");
    exit(0);
  }
  if (argc == 3 && !strcmp(argv[1], "save")) exit(run_all(argv[0], argv[2], 0));
  if (argc == 3 && !strcmp(argv[1], "check")) exit(run_all(argv[0], 0, argv[2]));
  printf("usage: %s save|check FILE\n", argv[0]);
  exit(1);
}

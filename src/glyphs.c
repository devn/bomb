/*
    bomb - automatic interactive visual stimulation
    SDL version: live camera frames and typed words as glyph images.

    The image modes (image rug on 's', fuse on 'F') use glyph images from
    suck/, held in global_images[].  This file writes other pictures into
    those slots: frames from a camera (^W) and words typed after pressing
    tab.  Brightness is what drives the image modes, so both are made
    bright-on-dark and high contrast, like the bundled glyphs.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include "defs.h"
#include "iris.h"
#include "bomb.h"
#include "image.h"
#include "image_db.h"

#if sdl_bomb

#include <SDL.h>
#include "sdl_bomb.h"
#include "pace.h"
#include "garden.h"
#include "ribbons.h"
#include "brush.h"
#include "mover.h"

int camera_active = 0;
char *sdl_camera_device = NULL;

void drive_with_image(int image_num);
void image_filter_down(Image *from, Image *to);
extern const unsigned char bomb_font5x8[95][8];

/* camera frames and rendered words are this size */
#define GW 320
#define GH 200

/* put an 8-bit grayscale picture into glyph slot image_num */
static void glyph_from_gray(int image_num, const unsigned char *g,
                            int w, int h) {
  Image *im = &global_images[image_num];
  Image *sm = &global_images_small[image_num];
  int i;
  if (NULL == image_allocate(im, w, h)) return;
  for (i = 0; i < w * h; i++) {
    Pixel p;
    p.r = p.g = p.b = g[i];
    p.a = 255;
    im->pixels[i] = p;
  }
  if (NULL == image_allocate(sm, w / SMALL_FACTOR, h / SMALL_FACTOR)) return;
  image_filter_down(im, sm);
}

static int in_image_mode(void) {
  return rule.rule == rule_rug_image || rule.rule == rule_fuse;
}

/* show glyph slot n: drive the image rug, switching to it if needed */
static void show_glyph(int n) {
  current_image = n;
  if (!in_image_mode())
    rule.rule = rule_rug_image;
  drive_with_image(n);
}

/* ---- typed words ---------------------------------------------------- */

/* split text into at most 3 lines, breaking at spaces, to make the
   letters as large as possible.  returns the number of lines. */
static int wrap(const char *text, char lines[3][40], int *longest) {
  int n = strlen(text), best_lines = 1, best_len = n, nl, i;
  /* try 1, 2 and 3 lines; pick the one with the biggest letters */
  double best_scale = 0;
  char tmp[3][40];
  for (nl = 1; nl <= 3; nl++) {
    int target = (n + nl - 1) / nl, line = 0, len = 0, maxlen = 0;
    const char *p = text;
    memset(tmp, 0, sizeof(tmp));
    while (*p && line < nl) {
      const char *sp = strchr(p, ' ');
      int wl = sp ? (int) (sp - p) : (int) strlen(p);
      if (len && len + 1 + wl > target && line < nl - 1) {
        line++;
        len = 0;
      }
      if (len) tmp[line][len++] = ' ';
      for (i = 0; i < wl && len < 39; i++) tmp[line][len++] = p[i];
      if (len > maxlen) maxlen = len;
      p += wl;
      while (*p == ' ') p++;
    }
    if (*p) continue;  /* didn't fit */
    {
      double sx = (double) (GW - 16) / (6 * maxlen);
      double sy = (double) (GH - 16) / (10 * (line + 1));
      double sc = sx < sy ? sx : sy;
      if (sc > best_scale + 0.01) {
        best_scale = sc;
        best_lines = line + 1;
        best_len = maxlen;
        memcpy(lines, tmp, sizeof(tmp));
      }
    }
  }
  *longest = best_len;
  return best_lines;
}

/* draw text with the 5x8 font, scaled, white on black, then soften it so
   the big square pixels melt smoothly */
static void render_word(const char *text, unsigned char *g) {
  char lines[3][40];
  static unsigned char tmp[GW * GH];
  int longest, nlines = wrap(text, lines, &longest);
  int scale, l, x, y, pass;
  int sx, sy;
  memset(g, 0, GW * GH);
  if (longest < 1) return;
  sx = (GW - 16) / (6 * longest);
  sy = (GH - 16) / (10 * nlines);
  scale = sx < sy ? sx : sy;
  if (scale < 1) scale = 1;
  for (l = 0; l < nlines; l++) {
    int len = strlen(lines[l]);
    int x0 = (GW - (6 * len - 1) * scale) / 2;
    int y0 = (GH - (10 * nlines - 2) * scale) / 2 + 10 * scale * l;
    int c;
    for (c = 0; c < len; c++) {
      int ch = (unsigned char) lines[l][c], r, b;
      if (ch < 32 || ch > 126) ch = '?';
      for (r = 0; r < 8; r++)
        for (b = 0; b < 5; b++)
          if (bomb_font5x8[ch - 32][r] & (0x10 >> b))
            for (y = 0; y < scale; y++)
              for (x = 0; x < scale; x++) {
                int px = x0 + (c * 6 + b) * scale + x;
                int py = y0 + r * scale + y;
                if (px >= 0 && px < GW && py >= 0 && py < GH)
                  g[py * GW + px] = 255;
              }
    }
  }
  /* soften: a few passes of a 3x3 box blur, scaled to the letter size */
  for (pass = 0; pass < scale / 3 + 1; pass++) {
    memcpy(tmp, g, GW * GH);
    for (y = 1; y < GH - 1; y++)
      for (x = 1; x < GW - 1; x++) {
        int s = 0, dx, dy;
        for (dy = -1; dy <= 1; dy++)
          for (dx = -1; dx <= 1; dx++)
            s += tmp[(y + dy) * GW + x + dx];
        g[y * GW + x] = s / 9;
      }
  }
}

/* ---- the live glyph: camera frames or a typed word ------------------

   The live glyph is kept in live[] and written into glyph slot live_slot.
   How it reaches the screen depends on the mode:
   - image rug ('s') showing that slot: it is the driving image, updated
     with every camera frame.
   - reaction-diffusion ('d'): it is the image layer the chemistry reads,
     as with the 'b' key.
   - every other mode: on each beat (or about once a second without
     beats) it is imprinted into the pattern, which then melts it away.
*/

extern board_t board[2], board2[2];
extern int dbuf, grad_state;
extern image8_t fb;
int rule_symmetry(int rule);

int word_active = 0;
int moving_active = 0;           /* a moving picture (^P) is the live glyph */
static unsigned char live[GW * GH];
static int live_slot = 0;
static int live_changed = 0;
static unsigned char level[(XSIZE + 2) * (YSIZE + 2)];  /* hysteresis */
static int levels_valid = 0;
static int last_beats = 0;
static Uint32 last_imprint = 0;

/* the word or camera picture, for the garden to fill; 0 = none on */
static int live_serial = 0;              /* counts the words */
const unsigned char *glyph_live(int *w, int *h, int *camera, int *serial) {
  *w = GW; *h = GH; *camera = camera_active || moving_active;
  *serial = live_serial;
  return camera_active || word_active || moving_active ? live : 0;
}

/* is the image rug showing the live glyph? */
static int rug_shows_live(void) {
  return rule.rule == rule_rug_image &&
         iclamp(current_image, N_RAM_IMAGES) == live_slot;
}

static int is_rd(void) {
  return rule.rule == rule_rd || rule.rule == rule_rd2;
}

static unsigned char live_at(int bx, int by) {   /* board coordinates */
  return live[(by * GH / (YSIZE + 2)) * GW + bx * GW / (XSIZE + 2)];
}

/* the image rug adds the image to the heat each frame, so brightness is
   speed, in only 4 steps (0-3).  a pixel near a step would flicker between
   speeds with every camera frame, so it changes step only when its
   brightness has clearly moved. */
/* (the boards lie in memory by columns, so these loops go down them) */
static void drive_rug(void) {
  int x, y;
  for (x = 0; x < XSIZE + 2; x++)
    for (y = 0; y < YSIZE + 2; y++) {
      int k = y * (XSIZE + 2) + x;
      double c = live_at(x, y) * 3.0 / 255.0;
      int l = level[k];
      if (!levels_valid || c > l + 0.7 || c < l - 0.7) l = (int) (c + 0.5);
      level[k] = (unsigned char) l;
      board2[0][x][y] = board2[1][x][y] = l;
    }
  levels_valid = 1;
}

/* reaction-diffusion reads board2 as its image, as drive_with_image
   writes it for rd */
static void drive_rd(void) {
  int x, y;
  static int n = 0;
  for (x = 0; x < XSIZE + 2; x++)
    for (y = 0; y < YSIZE + 2; y++)
      board2[0][x][y] = board2[1][x][y] = live_at(x, y);
  if (0 == n++ % 8) grad_state = 0;     /* refresh its gradient now and then */
}

/* static ('A') shows its image layer as lower-contrast noise */
static void drive_static(void) {
  int x, y;
  for (x = 0; x < XSIZE + 2; x++)
    for (y = 0; y < YSIZE + 2; y++)
      board2[0][x][y] = board2[1][x][y] = live_at(x, y) > 140;
}

/* blend the live glyph into the pattern, scaled into the part of the
   board the mode computes (a quarter for the 4-way symmetric modes) */
/* blends an 8-bit picture (sw x sh, contiguous) into the current view */
void glyph_imprint_from(const unsigned char *src, int sw, int sh,
                        double strength) {
  int sym = rule_symmetry(rule.rule);
  if (rule.rule == rule_garden) {   /* it blooms where the picture is bright */
    garden_fill(src, sw, sh);
    return;
  }
  if (rule.rule == rule_ribbons) {  /* ink for the flow to carry off */
    ribbons_imprint(src, sw, sh, strength);
    return;
  }
  if (rule.rule == rule_iris) {     /* pressed in at the tunnel's middle */
    iris_imprint(src, sw, sh, strength);
    return;
  }
  int w = XSIZE, h = YSIZE, x, y, m = rule.mask > 0 ? rule.mask : 255;
  board_t *b = &board[dbuf];
  if (sym == sym_tile4 || sym == sym_mirror4 || sym == sym_tile4_stack2) {
    w = SMALL_XSIZE;
    h = SMALL_YSIZE;
  } else if (sym == sym_mirror2 || rule.rule == rule_quad) {
    w = SMALL_XSIZE;                /* quad computes the left half */
  }
  if (sym == sym_frame_buffer)      /* slip smears the screen: hit harder */
    strength = strength * 1.5 > 1 ? 1 : strength * 1.5;
  for (y = 0; y < h; y++)
    for (x = 0; x < w; x++) {
      int v = src[(y * sh / h) * sw + x * sw / w];
      double a = strength * v / 255.0;
      if (sym == sym_frame_buffer) {
        unsigned char *p = fb.p + y * fb.stride + x;
        *p = (unsigned char) (*p + (v - *p) * a);
      } else if (sym == sym_tile4_stack2) {
        /* rd packs two chemicals per cell; seed it where bright, using the
           same packing as change_rules2 */
        if (v > 255 * (1 - 0.8 * strength)) {
          int t = v * m / 255;
          (*b)[x + 1][y + 1] = ((0xffff * t / m) << 16) |
                               (0xffff * (m - t / 2) / m);
        }
      } else {
        int old = (*b)[x + 1][y + 1];
        int target = (v * m) >> 8;
        (*b)[x + 1][y + 1] = old + (int) ((target - old) * a);
      }
    }
}

/* the pen's line and the blooms, pressed into the board a view grows from,
   about as often as the views step, so that it melts them.  the other views
   only show them */
static void press_marks(void) {
  static unsigned char index[BRUSH_W * BRUSH_H_], solid[BRUSH_W * BRUSH_H_];
  static Uint32 last = 0;
  Uint32 now = SDL_GetTicks();
  int x, y, any, m = rule.mask > 0 ? rule.mask : 255, half = m / 2;
  int sym = rule_symmetry(rule.rule), d = sym == sym_tile4 ? 2 : 1;   /* a small board */
  board_t *b = &board[dbuf];
  if (now - last < 30 || rule.rule == rule_static || rule.rule == rule_quad ||
      (sym != sym_one && sym != sym_tile4))
    return;
  last = now;
  any = brush_paint(index, solid, 1);
  if (!any) memset(solid, 0, sizeof solid);
  if (!(ribbons_marks(index, solid) | any)) return;
  for (y = 0; y < YSIZE / d; y++)
    for (x = 0; x < XSIZE / d; x++) {
      int i = y * d * BRUSH_W + x * d, old, v;
      if (!solid[i]) continue;
      old = (*b)[x + 1][y + 1];
      v = ((index[i] * m) >> 8) - old;             /* the short way round */
      if (v > half) v -= m + 1; else if (v < -half) v += m + 1;
      v = old + v * solid[i] / 320;
      (*b)[x + 1][y + 1] = v < 0 ? v + m + 1 : v > m ? v - m - 1 : v;
    }
}

/* show the live glyph in the image rug, switching to it if needed */
/* a sound patch's imprint destination */
void glyph_imprint(double strength) {
  if (!camera_active && !word_active && !moving_active) return;
  if (rug_shows_live() || rule.rule == rule_fuse || rule.rule == rule_static ||
      rule.rule == rule_garden || rule.rule == rule_ribbons)
    return;                       /* those modes show the picture directly */
  glyph_imprint_from(live, GW, GH, strength);
  last_imprint = SDL_GetTicks();
}

static void show_live(void) {
  show_glyph(live_slot);
  levels_valid = 0;
  drive_rug();
}

/* the word or camera picture was painted into an image slot; put a
   fresh picture there so it actually leaves the screen */
void file_to_image(int file_num, int image_num);
static void restore_live_slot(void) {
  file_to_image(R, live_slot);
  if (iclamp(current_image, N_RAM_IMAGES) == live_slot)
    drive_with_image(current_image);
  levels_valid = 0;
}

/* auto mode's own camera and words (see glyph_auto below); cleared when
   the performer takes over, so auto mode never ends what they started */
static int auto_cam_on = 0, auto_word_on = 0;
static mover_auto_t moving_auto;         /* .on: the moving picture is auto mode's */

/* auto mode's own camera or word is on: auto mode keeps its view */
int glyph_auto_showing(void) { return auto_cam_on || auto_word_on; }

static void word_show(const char *text, int quiet) {
  if (camera_active) {              /* the word replaces the camera */
    camera_close();
    camera_active = 0;
  }
  moving_active = 0;
  render_word(text, live);
  live_slot = iclamp(current_image, N_RAM_IMAGES);
  glyph_from_gray(live_slot, live, GW, GH);
  word_active = 1;
  live_serial++;
  if (rule.rule != rule_garden && rule.rule != rule_ribbons)
    show_live();                    /* they show the word themselves */
  if (!quiet) sdl_message("glyph: %s", text);
}

static void word_clear(int quiet) {
  if (!word_active) return;
  word_active = 0;
  restore_live_slot();
  if (!quiet) sdl_message("word cleared");
}

void glyph_set_word(const char *text) {
  auto_word_on = 0;
  if (*text) auto_cam_on = 0;       /* a typed word ends an auto camera */
  if (!*text) word_clear(0);        /* tab, return: clear the word */
  else word_show(text, 0);
}

/* ---- camera --------------------------------------------------------- */

static int camera_frames = 0;
static float cam_avg[GW * GH];      /* frames averaged over time */
static double cam_lo, cam_hi;       /* slowly following brightness range */

static void camera_stop(int quiet) {
  camera_close();
  camera_active = 0;
  restore_live_slot();
  if (!quiet) sdl_message("camera off");
}

/* 1 if the camera opened */
static int camera_start(int quiet) {
  char name[80], err[160];
  if (!camera_open(sdl_camera_device, name, sizeof(name), err, sizeof(err))) {
    if (!quiet) sdl_message("camera: %s", err);
    fprintf(stderr, "camera: %s\n", err);
    return 0;
  }
  camera_active = 1;
  word_active = moving_active = 0;
  camera_frames = 0;
  live_slot = iclamp(current_image, N_RAM_IMAGES);
  if (!quiet) sdl_message("camera: %s", name);   /* the picture follows */
  printf("camera: %s\n", name);
  return 1;
}

void glyph_toggle_camera(void) {
  auto_cam_on = auto_word_on = 0;   /* the performer has it now */
  if (camera_active) {
    /* on, but this mode only gets imprints: first go back to the image
       rug, where the camera is live.  pressed there, it turns off. */
    if (!rug_shows_live() && rule.rule != rule_fuse) {
      show_live();
      sdl_message("camera: image rug   (^W again: camera off)");
      return;
    }
    camera_stop(0);
    return;
  }
  camera_start(0);
}

int bomb_black(void);

/* ---- moving pictures -------------------------------------------------- */

#define MOVING_PRESS 0.25         /* into the image rug, each time it is drawn */
#define MOVING_PRESS_IN 0.12      /* into the other views */
static Uint32 moving_at = 0;            /* when the last one was drawn */

static void moving_draw(Uint32 now) {
  mover_frame((now - moving_at) / 1000.0, live);
  moving_at = now;
  glyph_from_gray(live_slot, live, GW, GH);
  live_changed = 1;
}

static void moving_stop(void) {
  moving_active = 0;
  restore_live_slot();
}

static void moving_start(int kind) {
  live_slot = iclamp(current_image, N_RAM_IMAGES);
  mover_start(kind);
  moving_active = 1;
  moving_draw(SDL_GetTicks());
  if (rule.rule == rule_rug_image) show_live();   /* else the view stays */
}

/* its name, "" = none is on */
const char *glyph_moving_name(void) {
  return moving_active ? mover_name[mover_kind()] : "";
}

/* views in which it hardly shows */
static int moving_lost(void) {
  int r = rule.rule;
  return r == rule_acidlife1 || r == rule_acidlife2 || r == rule_rug_brain ||
         r == rule_iris;
}

/* ^P: the first, the next ..., and after the last, off */
void glyph_next_moving(void) {
  auto_cam_on = auto_word_on = 0;       /* the performer's now */
  mover_by_hand(&moving_auto);
  if (moving_active && mover_kind() == MOVER_N - 1) {
    moving_stop();
    moving_auto.on = moving_auto.hand = 0;
    sdl_message("moving picture off");
    return;
  }
  if (!moving_active) {
    if (camera_active) { camera_close(); camera_active = 0; }
    word_active = 0;
    moving_start(0);
  } else
    mover_show(mover_kind() + 1);
  sdl_message("moving picture: %s", mover_name[mover_kind()]);
}

/* average frames over time (sensor noise otherwise makes the pattern
   twitch), let the brightness range follow slowly (otherwise the whole
   picture pumps as you move), then a contrast curve, so it reads like
   the bundled glyphs: bright on dark */
static void camera_process(const unsigned char *g) {
  int hist[256] = {0}, i, c, lo, hi, n = GW * GH;
  for (i = 0; i < n; i++) hist[g[i]]++;
  for (c = 0, i = 0; i < 256 && c < n / 50; i++) c += hist[i];
  lo = i;
  for (c = 0, i = 255; i >= 0 && c < n / 50; i--) c += hist[i];
  hi = i;
  if (0 == camera_frames) {
    for (i = 0; i < n; i++) cam_avg[i] = g[i];
    cam_lo = lo;
    cam_hi = hi;
  } else {
    for (i = 0; i < n; i++) cam_avg[i] += (g[i] - cam_avg[i]) * 0.35f;
    cam_lo += (lo - cam_lo) * 0.05;
    cam_hi += (hi - cam_hi) * 0.05;
  }
  {
    double range = cam_hi - cam_lo < 16 ? 16 : cam_hi - cam_lo;
    for (i = 0; i < n; i++) {
      double v = (cam_avg[i] - cam_lo) / range;
      if (v < 0) v = 0;
      if (v > 1) v = 1;
      v = v * v * (3 - 2 * v);          /* smoothstep: more contrast */
      live[i] = (unsigned char) (255 * v);
    }
  }
}

/* ---- auto mode: the camera now and then, and random words ------------
   Only while bomb plays by itself.  The camera comes on every 2-4 minutes
   for 10-20 s, at a section change if one comes within 30 s; a word shows
   every 30-90 s for 3-6 s, on a beat.  Both are pressed into the picture
   like a typed word, with no on-screen text.  Whatever the performer
   starts (^W, Tab) is theirs: auto mode never starts over it or ends it.
   Neither starts during a cut rotation, with the view locked (L), or when
   -rule leaves the image rug out: showing switches the view to it.  In
   listen mode that counts as a change of view, so one that is due waits
   until the view has been up 20 s (pace.c). */
extern int auto_mode, rot_active, rule_lock, rule_mask;
extern int bomb_section_count;              /* bomb.c: sections so far */
int pace_glyph_turn(int what);              /* bomb.c: may it start now? */
void pace_glyph_shown(int what);
int glyph_auto_camera = 1, glyph_auto_words = 1;   /* -noautocam, -noautowords */
int glyph_auto_moving = 1;                         /* -noautopictures */
const char *glyph_words_path = 0;           /* -words FILE; 0 = the dictionary */
double glyph_auto_scale = 1.0;              /* tests shorten the waits */
static int auto_cam_dead = 0;               /* the camera failed: stop trying */

static char **words = 0;
static int n_words = -1;                    /* -1: not loaded yet */

/* the dictionary's lowercase words of 4-9 letters (no names, no long
   technical words); a file given with -words is used as it is */
static void load_words(void) {
  const char *path = glyph_words_path ? glyph_words_path
                                      : "/usr/share/dict/words";
  char line[64];
  int cap = 0;
  FILE *f = fopen(path, "r");
  n_words = 0;
  if (!f) {
    fprintf(stderr, "bomb: no word list at %s\n", path);
    return;
  }
  while (fgets(line, sizeof line, f)) {
    int n = strcspn(line, "\r\n"), i, ok = n > 0;
    line[n] = 0;
    if (!glyph_words_path) {
      ok = n >= 4 && n <= 9;
      for (i = 0; ok && i < n; i++) ok = line[i] >= 'a' && line[i] <= 'z';
    }
    if (!ok) continue;
    if (n_words == cap) {
      cap = cap ? cap * 2 : 4096;
      words = realloc(words, cap * sizeof *words);
    }
    words[n_words++] = strdup(line);
  }
  fclose(f);
}

static Uint32 between(int lo_ms, int hi_ms) {
  return (Uint32) ((lo_ms + rand() % (hi_ms - lo_ms + 1)) * glyph_auto_scale);
}

static void glyph_auto(Uint32 now) {
  static Uint32 cam_due = 0, cam_off_at = 0, word_due = 0, word_off_at = 0;
  static Uint32 word_held = 0;          /* when the view last had to stay */
  static int started = 0, last_section = 0, last_auto_beat = 0;
  static Uint32 last_now = 0;
  int section, beat;
  if (!started) {
    started = 1;
    last_now = now;
    cam_due = now + between(120000, 240000);
    word_due = now + between(30000, 90000);
    last_section = bomb_section_count;
    last_auto_beat = sdl_beat_count;
  }
  section = bomb_section_count != last_section;
  beat = sdl_beat_count != last_auto_beat;
  last_section = bomb_section_count;
  last_auto_beat = sdl_beat_count;

  /* end what auto mode started, even if the performer took over the
     keys meanwhile (they took over the camera or word themselves if
     auto_cam_on / auto_word_on was cleared) */
  if (auto_cam_on && (!camera_active || now >= cam_off_at)) {
    if (camera_active && camera_frames == 0)
      auto_cam_dead = 1;              /* no picture in its whole turn */
    if (camera_active) camera_stop(1);
    auto_cam_on = 0;
    cam_due = now + between(120000, 240000);
  }
  if (auto_word_on && (!word_active || now >= word_off_at)) {
    word_clear(1);
    auto_word_on = 0;
    word_due = now + between(30000, 90000);
  }
  if (moving_auto.on && !moving_active)      /* a word or camera replaced it */
    moving_auto.on = moving_auto.hand = moving_auto.wait = 0;
  /* one started by hand stays while auto mode is off, then has its minute */
  if (glyph_auto_moving && (auto_mode || !moving_auto.hand)) {
    int was = moving_auto.on;
    int on = mover_auto(&moving_auto,
                        auto_mode && !camera_active && !word_active &&
                        !moving_active && !rot_active && !bomb_black() &&
                        !moving_lost(),
                        section || beat,
                        (now - last_now) / 1000.0 / glyph_auto_scale, rand);
    if (on && !was) moving_start(rand() % MOVER_N);
    if (was && !on) moving_stop();
  }
  last_now = now;
  if (rot_active) {                     /* after a rotation, a while yet */
    if ((Sint32) (cam_due - (now + 10000)) < 0) cam_due = now + 10000;
    if ((Sint32) (word_due - (now + 10000)) < 0) word_due = now + 10000;
  }
  if (!auto_mode || camera_active || word_active || moving_active || rot_active) return;
  if (rule_lock || !(rule_mask & (1 << rule_rug_image))) return;

  if (glyph_auto_camera && !auto_cam_dead && now >= cam_due &&
      pace_glyph_turn(PACE_CAMERA) &&
      (section || now >= cam_due + 30000 * glyph_auto_scale)) {
    if (camera_start(1)) {
      auto_cam_on = 1;
      cam_off_at = now + between(10000, 20000);
    } else {
      auto_cam_dead = 1;
    }
    pace_glyph_shown(PACE_CAMERA);
    return;
  }
  if (glyph_auto_words && now >= word_due && !pace_glyph_turn(PACE_WORD))
    word_held = now;
  else if (glyph_auto_words && now >= word_due &&
           (beat || (now >= word_due + 5000 * glyph_auto_scale &&
                     now >= word_held + 5000 * glyph_auto_scale))) {
    if (n_words < 0) load_words();
    if (n_words > 0) {
      word_show(words[rand() % n_words], 1);
      auto_word_on = 1;
      word_off_at = now + between(3000, 6000);
    } else {
      glyph_auto_words = 0;          /* no list: stop looking */
    }
    pace_glyph_shown(PACE_WORD);
  }
}

/* this frame's, for the cut rotation's hidden views (glyph_replay) */
static int rep_live = 0, rep_frame = 0;
static double rep_imprint = 0;

void glyph_frame(int frame) {
  static unsigned char g[GW * GH];
  Uint32 now;
  char err[200];
  rep_live = 0;
  rep_imprint = 0;
  rep_frame = frame;
  if (camera_active && camera_failed(err, sizeof(err))) {
    camera_close();
    camera_active = 0;
    if (auto_cam_on) auto_cam_dead = 1;   /* don't keep retrying it */
    else sdl_message("camera: %s", err);
    fprintf(stderr, "camera: %s\n", err);
  }
  glyph_auto(SDL_GetTicks());
  press_marks();
  if (camera_active && camera_grab(g, GW, GH)) {
    camera_process(g);
    glyph_from_gray(live_slot, live, GW, GH);   /* for 'v', fuse, ... */
    live_changed = 1;
    if (0 == camera_frames++) {
      if (rule.rule != rule_garden && rule.rule != rule_ribbons)
        show_live();                /* first frame: show it */
      live_changed = 0;
    }
  }
  if (moving_active && SDL_GetTicks() - moving_at >= 32) moving_draw(SDL_GetTicks());
  if (!camera_active && !word_active && !moving_active) return;
  rep_live = live_changed;
  if (rule.rule == rule_garden) {     /* it looks at the picture itself */
    live_changed = 0;
    return;
  }

  if (rule.rule == rule_ribbons) {    /* a little all the time, as it flows away */
    glyph_imprint_from(live, GW, GH, 0.15);
    live_changed = 0;
    last_beats = sdl_beat_count;
    return;
  }

  if (rug_shows_live()) {
    if (live_changed) {
      drive_rug();
      /* the rug takes seconds to soak a picture up; one that moves is
         pressed in as well, or it melts to mud */
      if (moving_active) glyph_imprint_from(live, GW, GH, MOVING_PRESS);
    }
    live_changed = 0;
    last_beats = sdl_beat_count;
    return;
  }
  if (rule.rule == rule_fuse) {       /* fuse uses the glyph slots itself */
    live_changed = 0;
    return;
  }
  if (rule.rule == rule_static) {     /* the image shows through the noise */
    if (live_changed || 0 == frame % 20) drive_static();
    live_changed = 0;
    return;
  }
  if (moving_active && rule.rule != rule_iris && !is_rd()) {
    /* a little all the time, so that it moves; not only on the beats */
    if (live_changed) {
      glyph_imprint_from(live, GW, GH, MOVING_PRESS_IN);
      rep_imprint = MOVING_PRESS_IN;
    }
    live_changed = 0;
    last_beats = sdl_beat_count;
    return;
  }
  if (is_rd() && live_changed) drive_rd();
  live_changed = 0;

  /* classic: imprint on each beat, or about once a second without beats.
     with a sound patch, imprints come through the patch (imprint route);
     a patch without one keeps the once-a-second imprint */
  now = SDL_GetTicks();
  {
    int due = sound_imprint_due(patch_imprint_mode(),
                                sdl_beat_count != last_beats,
                                now - last_imprint);
    last_beats = sdl_beat_count;
    if (due) {
      glyph_imprint_from(live, GW, GH, due / 10.0);
      last_imprint = now;
      rep_imprint = due / 10.0;
    }
  }
}

/* gives the view now in the globals (a hidden view of the cut rotation,
   swapped in) this frame's glyph, as glyph_frame gave the view on
   screen.  Returns 1 if something landed */
int glyph_replay(void) {
  if (!camera_active && !word_active && !moving_active) return 0;
  if (rug_shows_live() || rule.rule == rule_fuse || rule.rule == rule_garden ||
      rule.rule == rule_ribbons) return 0;
  if (rule.rule == rule_static) {
    if (!rep_live && 0 != rep_frame % 20) return 0;
    drive_static();
    return 1;
  }
  if (is_rd() && rep_live) drive_rd();
  if (rep_imprint > 0) glyph_imprint_from(live, GW, GH, rep_imprint);
  return rep_imprint > 0 || (is_rd() && rep_live);
}

#endif /* sdl_bomb */

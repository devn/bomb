/*
    sound_dest.c: applies a sound patch's output (patch.c) to bomb:
    speed, palette, pen, texture, ink splashes, flashes, imprints and
    section changes.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include "defs.h"
#include "bomb.h"
#include "patch.h"

extern board_t board[2], board2[2];
extern int dbuf;
extern image8_t fb;
extern int current_cmap[256 * 3];
int rule_symmetry(int rule);
void pulse_cmap_white();
void pulse_cmap_rotate();
void glyph_imprint(double strength);
void sound_section_change(void);
int bomb_black(void);          /* the performer faded to black */

/* palette filter state, from the last applied patch output */
static double f_bright = 1.0, f_sat = 1.0, f_tint = 0.5;
static double tint_k = 1.0;           /* how much of the tint shows */
static double splash_x = 0;           /* 0..1, drifts across the screen */
static unsigned speck_seed = 12345;
/* the rotor pen: one base size shared by pen and texture */
static int pen_base = -1, pen_written = -1;
static int nflash = 0;
static double splash_wait = 0, imprint_wait = 0;  /* rate limits */
int sound_splash_count = 0;    /* for -tune's status */
/* the warp layer (drawn in sdl.c): zoom and warp 0..1, rot -1..1, echo
   0..1 (0 = off: the picture shows as the view drew it) */
double warp_zoom = 0, warp_rot = 0, warp_amt = 0, warp_echo = 0;
/* flips (motion.h): 1 = as usual, -1 = reversed */
double sound_cycle_way = 1;    /* the palette's cycling */
double sound_travel_way = 1;   /* the way the pattern and its trails travel */
int sound_hit_frame = 0;       /* something landed this frame */
static int input_present = 1;
/* what landed this frame, so the cut rotation can give its hidden views
   the same (sound_dest_replay) */
#define REPLAY_MAX 8
static struct { int dest; double s, pitch, x; } replay[REPLAY_MAX];
static int replay_n = 0;
static double replay_tex = 0;

void sound_dest_reset(void) {
  f_bright = 1.0;
  f_sat = 1.0;
  f_tint = 0.5;
  warp_zoom = warp_rot = warp_amt = warp_echo = 0;
  if (pen_base > 0 && rule.rule == rule_rotorug && rule.bsize == pen_written)
    rule.bsize = pen_base;          /* put the pen back */
  pen_base = pen_written = -1;
}

/* with no sound input the palette is left alone, so a show started without
   a microphone isn't dark and gray */
void sound_dest_set_input(int present) { input_present = present; }

/* when to imprint the camera picture or word, as strength x 10 (0 = not
   now).  mode 0 is classic (each beat, else once a second); with a patch
   (1, 2) the patch handles events, and once a second stays as a fallback */
int sound_imprint_due(int mode, int beat_changed, unsigned ms_since_last) {
  if (mode == 0 && beat_changed) return 6;
  if (ms_since_last > 1000) return 4;
  return 0;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* bright scales toward black, sat blends toward gray, tint blends toward
   warm (below 0.5) or cool (above).  entries 0 and 255 are left alone. */
double dest_vivid = 0;          /* 0 = soft colors .. 1 = vivid */
int bomb_cmap_rest(int i);      /* how white place i is with no pulse, 0..255 */

void sound_palette_filter(const int *in, int *out) {
  int i, c;
  double tw = (f_tint < 0.5 ? 0.5 - f_tint : f_tint - 0.5) * 2 * 0.35;
  int wash[3];
  double lean[3], b = f_bright < 0.15 ? 0.15 : f_bright;
  wash[0] = f_tint < 0.5 ? 255 : 60; wash[1] = 140; wash[2] = f_tint < 0.5 ? 40 : 255;
  lean[0] = 1 - 0.3 * (f_tint - 0.5) * 2; lean[1] = 1; lean[2] = 2 - lean[0];
  memcpy(out, in, 256 * 3 * sizeof(int));
  if (b == 1.0 && f_sat == 1.0 && tw <= 0.0) return;
  for (i = 1; i < 255; i++) {
    const int *p = in + 3 * i;
    double y = 0.3 * p[0] + 0.59 * p[1] + 0.11 * p[2], white = 0;
    if (i < 30) {                /* a white pulse stays white */
      int low = p[0] < p[1] ? p[0] : p[1], over;
      if (p[2] < low) low = p[2];
      over = low - bomb_cmap_rest(i);
      if (low > 170 && over > 0)
        white = (low - 170) / 85.0 * (over < 40 ? over / 40.0 : 1);
    }
    for (c = 0; c < 3; c++) {
      double v = y + (p[c] - y) * f_sat;
      double soft = (v + (wash[c] - v) * tw) * b;   /* a color laid over all */
      double vivid = v * lean[c] * b;               /* the hues lean */
      v = soft + (vivid - soft) * dest_vivid;
      out[3*i+c] = clampi((int) (v + (p[c] - v) * white), 0, 255);
    }
  }
}

/* modes that use board2 as their own state, or fill the board from it */
static int protected_mode(void) {
  switch (rule.rule) {
  case rule_rug_brain: case rule_acidlife1: case rule_acidlife2:
  case rule_rug_anneal: case rule_rug_anneal2:
    return 1;
  }
  return 0;
}

/* the part of the board the current mode computes (as glyphs.c's imprint) */
static void region(int *w, int *h) {
  int sym = rule_symmetry(rule.rule);
  *w = XSIZE; *h = YSIZE;
  if (sym == sym_tile4 || sym == sym_mirror4 || sym == sym_tile4_stack2) {
    *w = SMALL_XSIZE; *h = SMALL_YSIZE;
  } else if (sym == sym_mirror2 || rule.rule == rule_quad)
    *w = SMALL_XSIZE;
}

/* the old bands effects: palette slide (either way round) and rotor pen */
static void cycle_effect(int amount) {
  int tmp[256 * 3], i, k = (int) (amount * sound_cycle_way) / 12;
  if (k == 0) return;
  k = (k % 254 + 254) % 254;
  memcpy(tmp, current_cmap, sizeof(tmp));
  for (i = 1; i < 255; i++) {
    int j = 1 + (i - 1 + k) % 254;
    current_cmap[3*i]   = tmp[3*j];
    current_cmap[3*i+1] = tmp[3*j+1];
    current_cmap[3*i+2] = tmp[3*j+2];
  }
}

/* rotor pen size from both the pen (amount 0..99) and texture (jitter
   -1..1 times v) routes, computed once from one base size */
static void rotor_pen(int has_pen, int amount, int has_tex, double v) {
  int b;
  if (rule.rule != rule_rotorug) { pen_base = -1; return; }
  if (!has_pen && !(has_tex && v > 0)) return;
  if (pen_base < 0 || rule.bsize != pen_written) pen_base = rule.bsize;
  b = has_pen ? pen_base + pen_base * amount / 50 : pen_base;
  if (has_tex && v > 0) {
    speck_seed = speck_seed * 1103515245u + 12345u;
    b += (int) (v * b / 2 * (((speck_seed >> 16) & 255) / 127.5 - 1.0));
  }
  if (b < 1) b = 1;
  pen_written = b;
  rule.bsize = b;
}

/* full strength is bands' flash: a white band, and every 4th beat a
   palette jump.  below that, a soft tint with no jump */
void pulse_cmap_soft(double strength);
/* how much of the picture a flash would light, 0..1: from none to most of it,
   as the view uses the palette */
static double flash_covers(void) {
  int x, y, n = 0;
  double lit = 0;
  for (y = 0; y < fb.height; y += 3)
    for (x = y % 5; x < fb.width; x += 5, n++) {
      int q = ((unsigned char *) fb.p)[y * fb.stride + x];
      if (q > 0 && q < 30) lit += q < 10 ? q / 10.0 : q < 20 ? 1 : (30 - q) / 10.0;
    }
  return n ? lit / n : 0;
}
#define FLASH_ROOM 0.12         /* it may light this much at full strength */

static void flash_effect(double strength) {
  if (bomb_black()) return;
  if (strength < 0.95) {
    double much = flash_covers();
    if (much > FLASH_ROOM) strength *= FLASH_ROOM / much;
    pulse_cmap_soft(strength);
    return;
  }
  if (0 == (++nflash & 3))
    pulse_cmap_rotate();      /* every 4th: a bigger flash */
  else
    pulse_cmap_white();
}

/* a soft disc of heat; height from pitch (low notes low), x drifting */
static void splash(double strength, double pitch) {
  int sym = rule_symmetry(rule.rule), w, h, r, cx, cy, x, y;
  int m = rule.mask > 0 ? rule.mask : 255;
  if (protected_mode()) return;
  region(&w, &h);
  r = 3 + (int) (9 * strength);
  cx = (int) (splash_x * (w - 1));
  cy = (int) ((1.0 - pitch) * (h - 1));
  for (y = cy - r; y <= cy + r; y++)
    for (x = cx - r; x <= cx + r; x++) {
      double d2 = (double) (x - cx) * (x - cx) + (double) (y - cy) * (y - cy);
      double a;
      if (x < 0 || x >= w || y < 0 || y >= h || d2 > (double) r * r) continue;
      a = strength * (1.0 - d2 / ((double) r * r + 1));
      if (sym == sym_frame_buffer) {
        u_char *p = fb.p + y * fb.stride + x;
        *p = (u_char) (*p + (255 - *p) * a);
      } else if (sym == sym_tile4_stack2) {
        if (a > 0.3) {               /* rd: seed the second chemical */
          int t = (int) (m * a);
          board[dbuf][x + 1][y + 1] = ((0xffff * t / m) << 16) |
                                      (0xffff * (m - t / 2) / m);
        }
      } else {
        int old = board[dbuf][x + 1][y + 1];
        int target = (int) (m * strength);
        board[dbuf][x + 1][y + 1] = old + (int) ((target - old) * a);
      }
    }
}

/* fine detail: rotor pen jitter, or heat specks in the rug modes */
static void texture(double v) {
  int w, h, i, n;
  if (v <= 0 || protected_mode() || rule.rule == rule_rotorug) return;
  if (rule.rule != rule_rug && rule.rule != rule_rug2 &&
      rule.rule != rule_rug3) return;
  region(&w, &h);
  n = (int) (v * 6 + 0.5);
  for (i = 0; i < n; i++) {
    int x, y;
    speck_seed = speck_seed * 1103515245u + 12345u;
    x = (int) ((speck_seed >> 8) % (unsigned) w);
    speck_seed = speck_seed * 1103515245u + 12345u;
    y = (int) ((speck_seed >> 8) % (unsigned) h);
    board[dbuf][x + 1][y + 1] = rule.mask > 0 ? rule.mask : 255;
  }
}

void sound_dest_apply(const patch_out_t *o, double dt) {
  int i;
  replay_n = 0;
  replay_tex = 0;
  f_bright = o->has[D_BRIGHT] && input_present ? o->cont[D_BRIGHT] : 1.0;
  f_sat = o->has[D_SAT] && input_present ? o->cont[D_SAT] : 1.0;
  f_tint = o->has[D_TINT] && input_present ? o->cont[D_TINT] : 0.5;
  /* the tint would lift black to a glow */
  tint_k += ((bomb_black() ? 0.0 : 1.0) - tint_k) / 8;
  f_tint = 0.5 + (f_tint - 0.5) * tint_k;
  if (o->has[D_CYCLE]) cycle_effect((int) (o->cont[D_CYCLE] * 99 + 0.5));
  rotor_pen(o->has[D_PEN], (int) (o->cont[D_PEN] * 99 + 0.5),
            o->has[D_TEXTURE], o->cont[D_TEXTURE]);
  if (o->has[D_TEXTURE]) {
    texture(o->cont[D_TEXTURE]);
    replay_tex = o->cont[D_TEXTURE];
  }
  warp_echo = o->has[D_ECHO] && input_present ? o->cont[D_ECHO] : 0;
  warp_zoom = o->has[D_ZOOM] ? o->cont[D_ZOOM] : 0;
  warp_rot = o->has[D_ROT] ? (o->cont[D_ROT] - 0.5) * 2 : 0;
  warp_amt = o->has[D_WARP] ? o->cont[D_WARP] : 0;
  splash_x += dt / 8.0;               /* crosses the screen in 8 s */
  if (splash_x >= 1.0) splash_x -= 1.0;
  splash_wait -= dt;
  imprint_wait -= dt;
  for (i = 0; i < o->nfire; i++) {
    double s = o->fire[i].strength;
    switch (o->fire[i].dest) {
    case D_SPLASH:                    /* at most 6 a second: busy playing */
      if (splash_wait <= 0) {         /* shouldn't turn into noise */
        splash(s, o->fire[i].pitch);
        if (replay_n < REPLAY_MAX) {
          replay[replay_n].dest = D_SPLASH;
          replay[replay_n].s = s;
          replay[replay_n].pitch = o->fire[i].pitch;
          replay[replay_n++].x = splash_x;
        }
        splash_wait = 1.0 / 6;
        sound_splash_count++;
        sound_hit_frame = 1;
      }
      break;
    case D_FLASH: flash_effect(s); sound_hit_frame = 1; break;
    case D_IMPRINT:                   /* at most 2 a second */
      if (imprint_wait <= 0) {
        glyph_imprint(s);
        imprint_wait = 0.5;
        if (replay_n < REPLAY_MAX) {
          replay[replay_n].dest = D_IMPRINT;
          replay[replay_n++].s = s;
        }
      }
      break;
    case D_CHANGE: sound_section_change(); break;
    }
  }
}

/* gives the view now in the globals (a hidden view of the cut rotation,
   swapped in) this frame's splashes, specks and imprints.  boards: the
   view keeps its state in board, so splashes and specks may land there.
   Returns how many landed */
int sound_dest_replay(int boards) {
  int i, n = 0;
  double x = splash_x;
  if (boards && replay_tex > 0) {
    texture(replay_tex);
    n++;
  }
  for (i = 0; i < replay_n; i++) {
    if (replay[i].dest == D_SPLASH) {
      if (!boards) continue;
      splash_x = replay[i].x;
      splash(replay[i].s, replay[i].pitch);
    } else
      glyph_imprint(replay[i].s);
    n++;
  }
  splash_x = x;
  return n;
}

void sound_dest_replay_clear(void) {
  replay_n = 0;
  replay_tex = 0;
}

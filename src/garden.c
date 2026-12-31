/*
    garden.c -- a living garden for bomb

    The picture is one field of petals.  Take the complex function
    f(z) = (z - a)^m (z - b)^n ..., with a flower's heart at each of a, b ...
    and as many petals round it as its power: the angle of f counts petals
    round the hearts, the logarithm of its size counts rows of them outward.
    Both are smooth everywhere, so petals never overlap or leave a gap, and
    where flowers meet, their petals grow into each other.  Sliding the rows
    outward makes every flower open without end.

    Flowers come and go without a seam as well: one heart splits into two
    that share its petals, or two drift together and are one.

    Colors are places in the palette that travel, so the colors, their
    cycling and the warp layer are bomb's own.

    It can also fill a shape: a word, the bright parts of the camera's
    picture, or of another view's, with smaller petals.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "defs.h"
#include "bomb.h"
#include "analysis.h"
#include "garden.h"

#define GW 320
#define GH 200
#define MAXF 6                  /* flowers */
#define STEP (1 / 30.0)         /* bomb steps its views 30 times a second */
#define HIDDEN 160              /* frames heard since a step: it isn't showing */
#define TAU 6.2831853f

enum { SH_NONE, SH_WORD, SH_CAMERA, SH_VIEW };

typedef struct {
  double x, y, vx, vy;
  double tx, ty;                /* where it is drifting to */
  int m;                        /* petals round it */
  int into;                     /* joining this one; -1 = none */
} heart_t;

static heart_t ht[MAXF];
static int nh = 0;
static double flow = 0;         /* rows slid outward, 0 .. ROWS */
static double tint = 0;         /* colors travelled, 0 .. 512 */
static double wander = 0, next_change = 0, since_section = 0;
static double surge = 0;        /* a beat pushes the rows out, and lets go */
static double pop = 0;          /* a hit turns petals white from their tips in */
static double twist = 0, vtwist = 0;    /* the rows wound round, on a spring */
static double lift[3] = { 0.5, 0.5, 0.5 };     /* bass, mid, treble, quick */
#define ROWS 1024
#define RINGS 6
static struct { double at, lit; } ring[RINGS];  /* light running outward, by row */
static int next_ring = 0, swing = 1;

/* what is heard until the next step */
static double in_int = 0, in_bass = 0.5, in_mid = 0.5, in_high = 0.5;
static int q_notes = 0, q_beats = 0, q_section = 0, q_accent = 0, unstepped = 0;
extern double sound_travel_way;                       /* sound_dest.c */
void bomb_new_palette(void);
void bomb_white_pulse(double strength);               /* palette places 1 .. 29 */
#define WHITE 15                /* the middle of them */

void garden_listen(const analysis_t *a, int beats) {
  in_int = a->intensity;
  in_bass = a->bass_rel; in_mid = a->mid_rel; in_high = a->high_rel;
  if (++unstepped > HIDDEN) {
    unstepped = HIDDEN;
    q_notes = q_beats = q_section = q_accent = 0;
    return;
  }
  q_beats += beats;
  q_section |= a->section;
  q_accent |= a->bass_accent;
  q_notes += a->n_notes;
}

/* ---- small sums ------------------------------------------------------- */

static double rnd01(void) { return (rand() % 10000) / 10000.0; }
static double mix(double a, double b) { return a + (b - a) * rnd01(); }

static float sines[1024];
static float sn(float x) { return sines[(int) (x * 162.97466f + 65536) & 1023]; }

/* atan2, near enough for petals */
static float angle(float y, float x) {
  float ax = fabsf(x), ay = fabsf(y);
  float k = ax > ay ? ay / (ax + 1e-6f) : ax / (ay + 1e-6f);
  float a = k * (1.0584f - 0.273f * k);
  if (ay > ax) a = 1.5708f - a;
  if (x < 0) a = 3.14159f - a;
  return y < 0 ? -a : a;
}

static float lg2(float x) {              /* log2, near enough for colors */
  union { float f; unsigned int i; } u;
  float m;
  u.f = x;
  m = (float) (int) ((u.i >> 23) & 255) - 127;
  u.i = (u.i & 0x7fffff) | 0x3f800000;
  return m + (-0.34484843f * u.f + 2.02466578f) * u.f - 1.67487759f;
}
/* up and down the palette, without its jump from 255 to 0 */
static int wave(double v) {
  int i = (int) v & 511;
  return i < 256 ? i : 511 - i;
}

/* ---- a shape to fill -------------------------------------------------- */

static float in[GH][GW];        /* pixels to its edge; negative outside */
static float seen[GH][GW];
static int shape = SH_NONE;
static double view_left = 0;    /* s until another view's picture is let go */
static double fill = 0;         /* 0 .. 1: how far the shape has come up */
#define FILL 0.7                /* seconds */
const unsigned char *glyph_live(int *w, int *h, int *camera, int *serial);

static float inside(double x, double y) {
  int ix = x < 0 ? 0 : x > GW - 1 ? GW - 1 : (int) x;
  int iy = y < 0 ? 0 : y > GH - 1 ? GH - 1 : (int) y;
  return in[iy][ix];
}

/* the distance to the nearest pixel of the other side by way of one that is
   v from its own edge and far away */
static float via(float v, float sign, float far) {
  float o = v * sign;
  return (o < 0 ? 0 : o) + far;
}
static float least(float a, float b) { return a < b ? a : b; }

/* one row of a sweep: from the row n already swept, then along the row */
static void sweep(float *row, const float *n, int way) {
  float s[GW], d[GW];
  int x;
  for (x = 1; x < GW - 1; x++) {
    float g = row[x] > 0 ? 1 : -1, a, b;
    a = least(row[x] * g, via(n[x], g, 1));
    b = least(via(n[x - 1], g, 1.41f), via(n[x + 1], g, 1.41f));
    s[x] = g;
    d[x] = least(a, b);
  }
  if (way > 0) for (x = 1; x < GW - 1; x++)
    row[x] = least(d[x], via(row[x - 1], s[x], 1)) * s[x];
  else for (x = GW - 2; x > 0; x--)
    row[x] = least(d[x], via(row[x + 1], s[x], 1)) * s[x];
}

static void take_shape(const unsigned char *p, int w, int h, float ease, float level) {
  int x, y, at[GW];
  for (x = 0; x < GW; x++) at[x] = x * w / GW;
  for (y = 0; y < GH; y++) {
    const unsigned char *q = p + (y * h / GH) * w;
    unsigned char row[GW];
    for (x = 0; x < GW; x++) row[x] = q[at[x]];
    for (x = 0; x < GW; x++) {
      seen[y][x] += (row[x] - seen[y][x]) * ease;
      in[y][x] = seen[y][x] > level ? 99 : -99;
    }
  }
  /* two sweeps: down, then back up */
  for (y = 1; y < GH; y++) sweep(in[y], in[y - 1], 1);
  for (y = GH - 2; y >= 0; y--) sweep(in[y], in[y + 1], -1);
}

void garden_fill(const unsigned char *pic, int w, int h) {
  double sum = 0, sq = 0, mean, dev;
  int i, n = w * h;
  if (shape == SH_WORD || shape == SH_CAMERA) return;
  for (i = 0; i < n; i++) sum += pic[i], sq += (double) pic[i] * pic[i];
  mean = sum / n;
  dev = sqrt(sq / n - mean * mean > 0 ? sq / n - mean * mean : 0);
  if (dev < 4) return;                  /* nothing to see in it */
  take_shape(pic, w, h, shape == SH_VIEW ? 0.6f : 1, (float) (mean + 0.25 * dev));
  shape = SH_VIEW;
  view_left = 4;
}

/* a word or the camera, if one is on.  what was there fades first */
static void look_for_shape(void) {
  static int last = -1;
  int w, h, camera, serial, to, fresh;
  const unsigned char *p = glyph_live(&w, &h, &camera, &serial);
  if (shape == SH_VIEW && (view_left -= STEP) <= 0) view_left = 0;
  to = p ? camera ? SH_CAMERA : SH_WORD : shape == SH_VIEW && view_left > 0 ? SH_VIEW : SH_NONE;
  fresh = to != shape || (to == SH_WORD && serial != last);
  if (fresh) {
    if (shape != SH_NONE && (fill -= STEP / FILL) > 0) return;
    fill = 0;
    shape = to;
    last = serial;
    if (p) take_shape(p, w, h, 1, camera ? 125 : 70);
  } else if (to == SH_CAMERA) take_shape(p, w, h, 0.25f, 125);
  if (shape != SH_NONE && (fill += STEP / FILL) > 1) fill = 1;
}

/* ---- the hearts ------------------------------------------------------- */

static void aim_heart(heart_t *f) {
  f->tx = mix(20, GW - 20);
  f->ty = mix(15, GH - 15);
}

static void sow(void) {
  static const int petals[3][3] = { { 6, 4, 4 }, { 5, 5, 4 }, { 8, 6, 0 } };
  int i, k = rand() % 3;
  nh = petals[k][2] ? 3 : 2;
  for (i = 0; i < nh; i++) {
    memset(ht + i, 0, sizeof ht[i]);
    ht[i].m = petals[k][i];
    ht[i].into = -1;
    aim_heart(ht + i);
    ht[i].x = ht[i].tx; ht[i].y = ht[i].ty;
  }
  next_change = mix(6, 12);
}

/* one flower buds off another, sharing out its petals */
static void split(void) {
  int i, big = 0;
  double way = mix(0, 2 * M_PI);
  if (nh >= 4) return;
  for (i = 1; i < nh; i++) if (ht[i].m > ht[big].m) big = i;
  if (ht[big].m < 6 || ht[big].into >= 0) return;
  ht[nh] = ht[big];
  ht[nh].m = 3 + rand() % (ht[big].m - 5);
  ht[big].m -= ht[nh].m;
  ht[nh].vx = 26 * cos(way); ht[nh].vy = 26 * sin(way);
  ht[big].vx -= 26 * cos(way); ht[big].vy -= 26 * sin(way);
  aim_heart(ht + nh);
  aim_heart(ht + big);
  nh++;
}

/* the two nearest drift together */
static void join(void) {
  int i, k, a = -1, b = -1;
  double best = 1e9;
  for (i = 0; i < nh; i++) if (ht[i].into >= 0) return;
  if (nh < 3) return;
  for (i = 0; i < nh; i++)
    for (k = 0; k < i; k++) {
      double d = hypot(ht[i].x - ht[k].x, ht[i].y - ht[k].y);
      if (d < best && ht[i].m + ht[k].m <= 11) best = d, a = i, b = k;
    }
  if (a >= 0) ht[a].into = b;
}

static void drift(double dt) {
  int i, k;
  double pull = 0.35 + 0.9 * in_int;
  for (i = 0; i < nh; i++) {
    heart_t *f = ht + i;
    double ax, ay;
    if (f->into >= 0) {
      heart_t *g = ht + f->into;
      double d = hypot(g->x - f->x, g->y - f->y) + 1e-6, v = (14 + 0.7 * d) * dt;
      if (d < 0.2) {                     /* they are one */
        g->m += f->m;
        ht[i] = ht[--nh];
        for (k = 0; k < nh; k++) if (ht[k].into == nh) ht[k].into = i;
        i--;
        continue;
      }
      if (v > d) v = d;
      f->x += (g->x - f->x) / d * v;
      f->y += (g->y - f->y) / d * v;
      continue;
    }
    if (hypot(f->tx - f->x, f->ty - f->y) < 12) aim_heart(f);
    ax = (f->tx - f->x) * 0.12 * pull; ay = (f->ty - f->y) * 0.12 * pull;
    for (k = 0; k < nh; k++) if (k != i && ht[k].into != i) {      /* keep apart */
      double dx = f->x - ht[k].x, dy = f->y - ht[k].y, d2 = dx * dx + dy * dy + 100;
      if (d2 < 8000) ax += 700 * dx / d2, ay += 700 * dy / d2;
    }
    /* back from the edges */
    if (f->x < 10) ax += 6 * (10 - f->x);
    if (f->x > GW - 10) ax -= 6 * (f->x - GW + 10);
    if (f->y < 10) ay += 6 * (10 - f->y);
    if (f->y > GH - 10) ay -= 6 * (f->y - GH + 10);
    f->vx += (ax - 0.9 * f->vx) * dt; f->vy += (ay - 0.9 * f->vy) * dt;
    f->x += f->vx * dt; f->y += f->vy * dt;
  }
}

static double wrap(double v, double m) { v = fmod(v, m); return v < 0 ? v + m : v; }

static void send_ring(double lit) {
  ring[next_ring].at = -7;
  ring[next_ring].lit = lit;
  next_ring = (next_ring + 1) % RINGS;
}

static void grow(double dt) {
  double to[3];
  int k;
  if (!nh) sow();
  to[0] = in_bass; to[1] = in_mid; to[2] = in_high;
  for (k = 0; k < 3; k++)
    lift[k] += (to[k] - lift[k]) * (1 - exp(-dt / (to[k] > lift[k] ? 0.04 : 0.3)));
  flow = wrap(flow + dt * (0.12 + 0.75 * in_int) * sound_travel_way, ROWS);
  tint = wrap(tint + dt * (8 + 40 * in_int) * sound_travel_way, 512);
  wander = fmod(wander + dt * (0.25 + 0.5 * in_int), 20 * M_PI);

  /* a beat: the rows step outward a little, and ease back.  a bass hit that
     stands out: further, and the whole field winds round and swings back */
  surge *= exp(-dt / 0.22);
  pop *= exp(-dt / 0.2);
  if (pop < 0.02) pop = 0;
  if (q_accent) {
    if (surge < 0.55) surge = 0.55;
    swing = -swing;
    vtwist += 0.55 * swing;
    send_ring(1);
    pop = 0.4 + 0.4 * in_int;
  } else if (q_beats) {
    if (surge < 0.1 + 0.14 * in_int) surge = 0.1 + 0.14 * in_int;
    send_ring(0.35 + 0.3 * in_int);
    if (pop < 0.06 + 0.2 * in_int) pop = 0.06 + 0.2 * in_int;
  } else if (q_notes) send_ring(0.2);
  vtwist += (-14 * twist - 2.6 * vtwist) * dt;
  twist += vtwist * dt;
  for (k = 0; k < RINGS; k++) if (ring[k].lit > 0) {
    ring[k].at += 11 * dt;
    if (ring[k].at > 5) ring[k].lit = 0;
  }
  /* white is kept up while petals or a ring are in it */
  {
    double w = 1.8 * pop;
    for (k = 0; k < RINGS; k++) if (ring[k].lit > 0.7) {
      double r = ring[k].lit * (5 - ring[k].at) / 8;
      if (r > w) w = r;
    }
    if (w > 0.05) bomb_white_pulse(w > 1 ? 1 : w);
  }

  since_section += dt;
  if (q_section && since_section > 10) {
    since_section = 0;
    next_change = 0;
    bomb_new_palette();
  }
  if ((next_change -= dt) <= 0) {
    if (nh >= 4 || (nh == 3 && rnd01() < 0.4)) join(); else split();
    next_change = mix(7, 15);
  }
  q_notes = q_beats = q_section = q_accent = 0;
  drift(dt);
}

/* ---- the petals ------------------------------------------------------- */

#define NU 1024
static float tip[NU + 1];       /* how far out a petal's edge is, across it */
static float mid[NU + 1];       /* 1 along its middle, -1 at its sides */

/* one row of the field, a sum at a time across the row, so that the compiler
   can do several pixels at once */
static float fx[GW], fy[GW];    /* where each pixel looks */
static float fu[GW], fv[GW];    /* turns round the hearts, and rows outward */
static float fg[GW];            /* how fast f turns there, radians a pixel */

static void field(float y, float wx, const float *wy, const float *hx,
                  const float *hy, const float *hm, float wind) {
  float re[GW], im[GW], gx[GW], gy[GW], dx[GW], dy[GW], t;
  int i, k, x;
  for (x = 0; x < GW; x++) {
    fx[x] = x + wx; fy[x] = y + wy[x];
    re[x] = 1; im[x] = gx[x] = gy[x] = 0;
  }
  for (i = 0; i < nh; i++) {
    float ax = hx[i], ay = hy[i], m = hm[i];
    for (x = 0; x < GW; x++) {
      float ex = fx[x] - ax, ey = fy[x] - ay, r = m / (ex * ex + ey * ey + 0.5f);
      gx[x] += ex * r; gy[x] += ey * r;
      dx[x] = ex * (1 / 30.0f); dy[x] = ey * (1 / 30.0f);
    }
    for (k = ht[i].m; ; ) {              /* times (dx, dy) to the m */
      if (k & 1) for (x = 0; x < GW; x++) {
        t = re[x] * dx[x] - im[x] * dy[x];
        im[x] = re[x] * dy[x] + im[x] * dx[x];
        re[x] = t;
      }
      if (!(k >>= 1)) break;
      for (x = 0; x < GW; x++) {
        t = dx[x] * dx[x] - dy[x] * dy[x];
        dy[x] = 2 * dx[x] * dy[x];
        dx[x] = t;
      }
    }
  }
  for (x = 0; x < GW; x++) {
    fv[x] = 0.11032f * lg2(re[x] * re[x] + im[x] * im[x] + 1e-30f);  /* ln|f| / 2 pi */
    fu[x] = angle(im[x], re[x]) / TAU + wind * fv[x];
    fg[x] = sqrtf(gx[x] * gx[x] + gy[x] * gy[x]);
  }
}

/* petals have soft edges: a shadow on the one beneath, a light rim, and a
   melt from one into the other.  widths are in rows */
#define SHADOW 0.7f
#define DARK 0.62f
#define RIM 0.4f
#define MELT 0.24f

static float petal(int row, float below, float m, float deep, float color) {
  return (float) wave(61 * (row & 511) + deep * below + 22 * m - color + 32768);
}
static float ease(float t) {
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return t * t * (3 - 2 * t);
}

static void draw_garden(image8_t *fb) {
  static float wx[GH], wy[GW];
  float bend = (float) wander, slide = (float) (flow + surge), wind = (float) twist;
  float len = (float) (1.2 + 0.35 * lift[0]), rim = (float) (0.1 + 0.4 * lift[2]);
  float deep = (float) (95 + 80 * lift[1]), blaze = (float) (pop > 0 ? 0.85 * pop : -MELT), color = (float) tint, full = (float) fill;
  float hx[MAXF], hy[MAXF], hm[MAXF], ra[RINGS], rl[RINGS];
  int x, y, i, k, nr = 0, whole = (int) floor(slide);
  if (!sines[1]) for (i = 0; i < 1024; i++) sines[i] = (float) sin(i * M_PI / 512);
  if (!mid[0]) for (i = 0; i <= NU; i++) {
    tip[i] = (float) pow(fabs(cos(M_PI * i / NU)), 0.62);
    mid[i] = (float) cos(2 * M_PI * i / NU);
  }
  slide -= whole;
  for (i = 0; i < nh; i++) {
    hx[i] = (float) ht[i].x; hy[i] = (float) ht[i].y; hm[i] = (float) ht[i].m;
  }
  for (k = 0; k < RINGS; k++) if (ring[k].lit > 0) {
    ra[nr] = (float) ring[k].at;
    rl[nr++] = (float) ring[k].lit * 0.6f;
  }
  for (y = 0; y < GH; y++) wx[y] = 7 * sn(y * 0.03f + bend) + 3 * sn(y * 0.071f - bend);
  for (x = 0; x < GW; x++) wy[x] = 7 * sn(x * 0.027f - bend) + 3 * sn(x * 0.06f + bend);
  for (y = 0; y < GH; y++) {
    unsigned char *out = fb->p + y * fb->stride;
    field(y + 0.0f, wx[y], wy, hx, hy, hm, wind);
    for (x = 0; x < GW; x++) {
      float u = fu[x], v = fv[x], fine = fg[x], below = 0, shade, c, many = 1, ix = 0, t;
      int j, a, b, at;
      if (full > 0) {
        ix = inside(fx[x], fy[x]);
        if (ix > 0) many = 2;            /* smaller petals in the shape */
      }
      u *= many;
      v = v * many * 1.6f - slide + 64;
      fine = many * fine;                /* radians a pixel */
      /* rows lie inner over outer: the first that reaches here */
      a = (int) ((u + 8) * NU) & (NU - 1);
      b = (a + NU / 2) & (NU - 1);
      for (j = (int) v - 1; ; j++) {
        at = (j - whole) & 1 ? b : a;
        below = j + len * tip[at] - v;
        if (below > 0 || j > v + 1) break;
      }
      shade = v - (j - 1 + len * tip[at == a ? b : a]);     /* out from the one above */
      c = petal(j - whole, below, mid[at], deep, color);
      if (shade < SHADOW) c *= DARK + (1 - DARK) * ease(shade / SHADOW);
      if (below < RIM) { t = 1 - below / RIM; c += (255 - c) * rim * t * t; }
      if (below < blaze + MELT) c = WHITE + (c - WHITE) * ease((below - blaze) / MELT);
      if (below < MELT) {                /* its edge melts into the one beneath */
        int o = at == a ? b : a;
        t = DARK * petal(j + 1 - whole, j + 1 + len * tip[o] - v, mid[o], deep, color);
        c = t + (c - t) * ease(below / MELT);
      }
      for (k = 0; k < nr; k++) {
        t = v - 64 + slide - ra[k] * many;
        if (t > -1 && t < 1) {
          if (rl[k] > 0.7f && t * t < 0.5f) c = WHITE;
          else c += (255 - c) * rl[k] * (1 - t * t);
        }
      }
      if (fine > 0.9f) {                 /* by a heart they are too small to see */
        t = (fine - 0.9f) * 0.9f;
        c += ((float) wave(40 * (v - 64) - 2 * color + 32768) - c) * (t < 1 ? t : 1);
      }
      if (full > 0) {                    /* dim outside, a dark line round it */
        if (ix <= 0) c *= 1 - 0.72f * full;
        else if (ix < 1.5f) c *= 1 - full;
      }
      out[x] = (unsigned char) (c < 0 ? 0 : c > 255 ? 255 : c);
    }
  }
}

void step_rule_garden(int frame, rule_t *p, image8_t *fb) {
  unstepped = 0;
  look_for_shape();
  grow(STEP);
  draw_garden(fb);
}

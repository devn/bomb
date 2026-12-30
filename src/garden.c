/*
    garden.c -- a living garden for bomb

    Points spread evenly over the picture each own the ground nearer to them
    than to any other: a cell.  One flower grows in each cell and is cut off
    at its edge, so however they swell, flowers never overlap.  They hang on
    one plant that branches out from a root, stem by stem, under the blooms.

    Everything is drawn as places in the palette that travel, so the colors,
    their cycling and the warp layer are bomb's own.

    It can also fill a shape: a word, whose flowers pack inside its letters;
    the camera's picture, or another view's, where they bloom in its bright
    parts and stay shut in the dark.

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
#define MAXS 160
#define BIN 10                  /* pixels: each bin looks at its own few sites */
#define NEAR 10
#define STEP (1 / 30.0)         /* bomb steps its views 30 times a second */
#define HIDDEN 160              /* frames heard since a step: it isn't showing */

enum { K_PETALS, K_SPIRAL, K_CLUSTER, K_FERN, K_N };
enum { D_RADIAL, D_VEINS, D_SPOTS, D_TWOTONE, D_N };
enum { SH_NONE, SH_WORD, SH_CAMERA, SH_VIEW };

/* a species, and then each flower's own take on it */
typedef struct {
  int kind, n, layers, deco;
  double base, point;           /* how deep the petals part; round .. spiky */
  double lop, lop2, ruffle, curl;      /* lopsided, two-sided, frilly, twisted */
  double squash, heart;         /* seen from the side; the eye's size */
  double tun;                   /* 1 / log2(heart), for the tunnel in it */
  double hue, step;             /* color, and from layer to layer */
} flower_t;

typedef struct {
  double hx, hy, x, y;          /* home, and where it is now */
  double heavy, w;              /* how it pushes its neighbours: its own, now */
  double room, size;            /* the radius there is for it; and it has */
  double open, want, wait;      /* 0 shut .. 1 in bloom; s until its stem starts */
  double glow, rot, spin, tilt;
  double pop;                   /* a pulse just reached it: 1, fading */
  double sx, sy, vx, vy;        /* swung off its place, on a spring */
  double far;                   /* from the root */
  int up;                       /* the one its stem comes from; -1 = the root */
  double bend, grown, thick;    /* its stem: 0 .. 1 grown */
  int tendril;
  double cx, cy, tx, ty;        /* the stem's bend, and its tip */
  double aim;                   /* the way the tip points; a frond follows it */
  double life, wilt;            /* s left to it; then 0 .. 1 withered */
  int drawn;                    /* edge is filled in */
  float edge[4][256];           /* each layer's outline, all the way round */
  float seed[40][2];            /* a cluster's little ones, where they are now */
  flower_t g;
} site_t;

static site_t st[MAXS];
static int ns = 0;
static double flow = 0, wander = 0, regrow = 0, thump = 0.5;
static double punch = 0;        /* a beat: 1 at once, gone in half a second */
static double lift[3] = { 0.5, 0.5, 0.5 };     /* bass, mid, treble, quick */
#define PULSES 6
#define PULSE_SPEED 520.0       /* pixels a second, out from the root */
static double pulse[PULSES];    /* how far each has run; negative = none */
static double pulse_hit[PULSES];         /* and how strong it is */
static int next_pulse = 0, swing = 1;
static float wx[GH], wy[GW];    /* how far the picture is bent, by row, column */
static float vq[GH][GW];        /* the stems: 0 middle .. 1 edge, 9 = none */
static unsigned char vv[GH][GW];

/* what is heard until the next step */
static double in_int = 0, in_bass = 0.5, in_mid = 0.5, in_high = 0.5, q[16];
static int nq = 0, q_beats = 0, q_section = 0, q_accent = 0, unstepped = 0;
extern double sound_travel_way;                       /* sound_dest.c */
void bomb_new_palette(void);

void garden_listen(const analysis_t *a, int beats) {
  int i;
  in_int = a->intensity;
  in_bass = a->bass_rel;
  in_mid = a->mid_rel;
  in_high = a->high_rel;
  if (++unstepped > HIDDEN) {
    unstepped = HIDDEN;
    nq = q_beats = q_section = q_accent = 0;
    return;
  }
  q_beats += beats;
  q_section |= a->section;
  q_accent |= a->bass_accent;
  for (i = 0; i < a->n_notes && nq < 16; i++) q[nq++] = a->notes[i].pitch;
  if (a->onset && nq < 16) q[nq++] = a->pitch;
}

/* ---- small sums ------------------------------------------------------- */

static double rnd01(void) { return (rand() % 10000) / 10000.0; }
static double mix(double a, double b) { return a + (b - a) * rnd01(); }

static float sines[1024];
static float sn(float x) { return sines[(int) (x * 162.97466f + 65536) & 1023]; }
static float cs(float x) { return sines[(int) (x * 162.97466f + 65792) & 1023]; }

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
static float pw2(float x) {              /* 2 to the x, for -30 .. 0 */
  union { float f; unsigned int i; } u;
  int k = (int) (x + 64) - 64;
  x -= k;
  u.i = (unsigned int) (k + 127) << 23;
  return u.f * (1 + x * (0.6565f + 0.3435f * x));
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
static double leave = 0;        /* 0 .. 1: withering, for a new shape */
#define LEAVE 0.7               /* seconds */
const unsigned char *glyph_live(int *w, int *h, int *camera, int *serial);

static float inside(double x, double y) {
  int ix = x < 0 ? 0 : x > GW - 1 ? GW - 1 : (int) x;
  int iy = y < 0 ? 0 : y > GH - 1 ? GH - 1 : (int) y;
  return in[iy][ix];
}

/* the distance to the nearest pixel of the other side by way of x, y */
static float via(int y, int x, float sign, float far, float d) {
  float o = in[y][x] * sign;
  o = (o < 0 ? 0 : o) + far;
  return o < d ? o : d;
}

static void take_shape(const unsigned char *p, int w, int h, float ease, float level) {
  int x, y;
  for (y = 0; y < GH; y++)
    for (x = 0; x < GW; x++) {
      seen[y][x] += (p[(y * h / GH) * w + x * w / GW] - seen[y][x]) * ease;
      in[y][x] = seen[y][x] > level ? 99 : -99;
    }
  /* two sweeps: down, then back up */
  for (y = 1; y < GH; y++)
    for (x = 1; x < GW - 1; x++) {
      float s = in[y][x] > 0 ? 1 : -1, d = in[y][x] * s;
      d = via(y - 1, x, s, 1, d); d = via(y, x - 1, s, 1, d);
      d = via(y - 1, x - 1, s, 1.41f, d); d = via(y - 1, x + 1, s, 1.41f, d);
      in[y][x] = d * s;
    }
  for (y = GH - 2; y >= 0; y--)
    for (x = GW - 2; x > 0; x--) {
      float s = in[y][x] > 0 ? 1 : -1, d = in[y][x] * s;
      d = via(y + 1, x, s, 1, d); d = via(y, x + 1, s, 1, d);
      d = via(y + 1, x + 1, s, 1.41f, d); d = via(y + 1, x - 1, s, 1.41f, d);
      in[y][x] = d * s;
    }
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

/* a word or the camera, if one is on */
static void look_for_shape(void) {
  static int last = -1;
  int w, h, camera, serial, was = shape, to;
  const unsigned char *p = glyph_live(&w, &h, &camera, &serial);
  to = p ? camera ? SH_CAMERA : SH_WORD : was == SH_VIEW ? SH_VIEW : SH_NONE;
  /* into a shape or out of it: what is there withers first */
  if (to != was && (p || was != SH_VIEW)) to = -1;
  if (to < 0 || (to == SH_WORD && serial != last)) {
    if (ns && (leave += STEP / LEAVE) < 1) return;
    ns = 0;
    leave = 0;
  } else if (leave > 0 && (leave -= STEP / LEAVE) < 0) leave = 0;
  if (p) {
    shape = camera ? SH_CAMERA : SH_WORD;
    if (shape == SH_CAMERA || !ns)
      take_shape(p, w, h, shape == SH_CAMERA && was == SH_CAMERA ? 0.25f : 1,
                 shape == SH_WORD ? 70 : 125);
    last = serial;
  } else if (was == SH_WORD || was == SH_CAMERA) {
    shape = SH_NONE;
  } else if (was == SH_VIEW && (view_left -= STEP) <= 0)
    shape = SH_NONE;
}

/* ---- sowing ----------------------------------------------------------- */

static flower_t species(void) {
  flower_t g;
  double r = rnd01();
  g.kind = r < 0.6 ? K_PETALS : r < 0.73 ? K_SPIRAL : r < 0.84 ? K_CLUSTER : K_FERN;
  r = rnd01();
  g.n = r < 0.75 ? 3 + rand() % 5 : r < 0.92 ? 7 + rand() % 6 : 13 + rand() % 12;
  g.layers = 1 + rand() % (g.n > 12 ? 2 : 4);
  g.deco = rand() % D_N;
  g.base = mix(0.08, 0.7);
  g.point = exp(mix(-1.4, 1.1));
  g.lop = rnd01() < 0.3 ? mix(0.1, 0.35) : 0;
  g.lop2 = rnd01() < 0.25 ? mix(0.15, 0.4) : 0;
  g.ruffle = rnd01() < 0.35 ? mix(0.04, 0.12) : 0;
  g.curl = rnd01() < 0.4 ? mix(-1.6, 1.6) : 0;
  g.squash = rnd01() < 0.5 ? 1 : mix(1.2, 2.1);
  g.heart = mix(0.2, 0.42);
  g.tun = log(2) / log(g.heart);
  g.hue = 511 * rnd01();
  g.step = mix(40, 150);
  return g;
}

static flower_t kinds[4];       /* what grows now, but for a few strays */
static int nk = 0;
static void new_kinds(void) {
  nk = 2 + rand() % 3;
  { int i; for (i = 0; i < nk; i++) kinds[i] = species(); }
}

static flower_t own_take(flower_t g) {
  g.n += rand() % 3 - 1;
  if (g.n < 3) g.n = 3;
  if (g.n > 31) g.n = 31;               /* seed has room for 9 more */
  g.base *= mix(0.5, 1.5);
  if (g.base > 0.72) g.base = 0.72;     /* or they are all plain discs */
  g.point *= mix(0.55, 1.8);
  g.curl += mix(-0.3, 0.3);
  g.hue += mix(-70, 70);
  g.squash *= mix(0.9, 1.15);
  if (g.squash < 1) g.squash = 1;
  if (shape == SH_WORD) {               /* small ones, seen face on */
    if (g.squash > 1.25) g.squash = 1.25;
    if (g.kind == K_FERN) g.kind = K_PETALS;
  }
  return g;
}

/* where the petals end, worked out once, as the flower starts */
static void draw_petals(site_t *s) {
  const flower_t *g = &s->g;
  int t, j;
  for (t = 0; t < g->layers; t++)
    for (j = 0; j < 256; j++) {
      double th = j * M_PI / 128, p = th + t * M_PI / g->n;
      double f = g->base + (1 - g->base) * pow(fabs(cos(p * g->n / 2)), g->point);
      f *= 1 + g->lop * cos(th) + g->lop2 * cos(2 * th);
      f += g->ruffle * cos(p * g->n * 5);
      s->edge[t][j] = (float) (f * (1 - t * 0.8 / g->layers));
    }
  s->drawn = 1;
}

/* evenly: each point is the furthest of 16 tries from the rest, and in a
   word also down the middle of its strokes */
static void spread(void) {
  static int spots[GW * GH];
  int i, j, t, nspots = 0;
  ns = 14 + rand() % 14;
  if (shape == SH_CAMERA) ns = 110;
  if (shape == SH_WORD) {
    for (i = 0; i < GW * GH; i++) if (in[i / GW][i % GW] >= 3) spots[nspots++] = i;
    if (nspots) ns = nspots / 230 < 12 ? 12 : nspots / 230 > MAXS ? MAXS : nspots / 230;
  }
  for (i = 0; i < ns; i++) {
    double best = -1;
    memset(st + i, 0, sizeof(st[i]));
    for (t = 0; t < 16; t++) {
      double x = mix(-12, GW + 12), y = mix(-12, GH + 12), d = 900;
      if (nspots) { j = spots[rand() % nspots]; x = j % GW; y = j / GW; }
      for (j = 0; j < i; j++) {
        double dx = st[j].hx - x, dy = st[j].hy - y, e = dx * dx + dy * dy;
        if (e < d || (!j && !nspots)) d = e;
      }
      if (nspots) d *= inside(x, y) * inside(x, y);
      if (d > best) { best = d; st[i].hx = x; st[i].hy = y; }
    }
  }
}

static void sow(void) {
  double rx = mix(0, GW), ry = GH * (rnd01() < 0.6 ? 1.05 : rnd01());
  double far[MAXS];
  int i, j, root = 0;
  new_kinds();
  spread();
  for (i = 0; i < ns; i++) {
    site_t *s = st + i;
    double r = rnd01();
    s->x = s->hx; s->y = s->hy;
    s->g = own_take(rnd01() < 0.2 ? species() : kinds[rand() % nk]);
    s->heavy = shape == SH_WORD || shape == SH_CAMERA ? 0.3 * r :
               r < 0.15 ? 1.3 : r < 0.4 ? 0.5 : r < 0.7 ? 0 : -0.5;
    s->rot = mix(0, 2 * M_PI);
    s->tilt = mix(0, M_PI);
    s->spin = (rand() & 1 ? 1 : -1) * mix(0.05, 0.5);
    s->want = mix(0.6, 1);
    s->life = mix(8, 45);
    s->bend = (rand() & 1 ? 1 : -1) * mix(0.15, 0.5);
    s->tendril = rnd01() < (shape == SH_NONE || shape == SH_VIEW ? 0.6 : 0.22);
    far[i] = hypot(s->hx - rx, s->hy - ry);
    if (far[i] < far[root]) root = i;
  }
  if (st[root].g.kind == K_FERN) st[root].g.kind = K_PETALS;
  /* each stem comes from the nearest flower nearer the root; not from a
     frond, as nothing grows out of a leaf */
  for (i = 0; i < ns; i++) {
    site_t *s = st + i;
    double best = 1e9;
    int small = shape == SH_WORD || shape == SH_CAMERA;
    s->up = -1;
    s->far = far[i];
    s->wait = far[i] / (small ? 180 : 90);
    s->thick = (3.4 - far[i] / 110) * (small ? 0.5 : 1);
    if (s->thick < 1.1) s->thick = 1.1;
    for (j = 0; j < ns; j++) {
      double d = hypot(s->hx - st[j].hx, s->hy - st[j].hy);
      if (far[j] < far[i] && d < best && st[j].g.kind != K_FERN) best = d, s->up = j;
    }
    if (s->up >= 0) s->aim = atan2(s->hy - st[s->up].hy, s->hx - st[s->up].hx);
  }
  for (i = 0; i < PULSES; i++) pulse[i] = -1;
  regrow = 0;
}

/* ---- living ----------------------------------------------------------- */

static int bears(int i) {                /* does a stem grow from it? */
  int k;
  for (k = 0; k < ns; k++) if (st[k].up == i) return 1;
  return 0;
}

/* withered: another flower buds where stems still need it.  at the end of a
   branch the bare stem draws back, and a shoot comes up somewhere else */
static void replace(int i, double dt) {
  site_t *s = st + i;
  int branch = shape == SH_CAMERA || s->up < 0 || bears(i), t, k;
  double best = -1;
  if (!branch && (s->grown -= dt * 1.1) > 0) return;
  s->g = own_take(rnd01() < 0.2 ? species() : kinds[rand() % nk]);
  if (branch && s->g.kind == K_FERN) s->g.kind = K_PETALS;
  s->drawn = 0;
  s->wilt = s->open = s->glow = 0;
  s->life = mix(15, 50);
  s->want = 1;
  s->spin = (rand() & 1 ? 1 : -1) * mix(0.05, 0.5);
  if (branch) return;
  for (t = 0; t < 16; t++) {             /* the emptiest of 16 places */
    double x = mix(-12, GW + 12), y = mix(-12, GH + 12), d = 1e9;
    for (k = 0; k < ns; k++) if (k != i) {
      double e = hypot(st[k].hx - x, st[k].hy - y);
      if (e < d) d = e;
    }
    if (d > best) best = d, s->hx = x, s->hy = y;
  }
  best = 1e9;
  for (k = 0; k < ns; k++)               /* off the nearest that stands */
    if (k != i && st[k].grown >= 1 && st[k].wilt <= 0 && st[k].g.kind != K_FERN) {
      double e = hypot(st[k].hx - s->hx, st[k].hy - s->hy);
      if (e < best) best = e, s->up = k;
    }
  s->x = s->hx; s->y = s->hy;
  s->sx = s->sy = s->vx = s->vy = s->room = s->size = s->grown = 0;
  s->far = st[s->up].far + hypot(st[s->up].hx - s->hx, st[s->up].hy - s->hy);
  if (s->far > 480) s->far = 480;
  s->thick = st[s->up].thick * 0.75;
  if (s->thick < 1.1) s->thick = 1.1;
  s->aim = atan2(s->hy - st[s->up].hy, s->hx - st[s->up].hx);
}

static void live(double dt) {
  int i;
  for (i = 0; i < ns; i++) {
    site_t *s = st + i;
    if (s->wait > 0 || (s->wilt <= 0 && s->grown < 1)) continue;
    if (s->wilt <= 0 && (s->life -= dt * (0.6 + 0.8 * in_int)) > 0) continue;
    if ((s->wilt += dt / 1.3) >= 1) {
      s->wilt = 1;
      replace(i, dt);
    }
  }
}

/* ---- growing ---------------------------------------------------------- */

/* where its stem bends and ends.  a flower sits on its tip; a frond starts
   there and points the way the stem does, so it turns as the stem sways */
static void hang(site_t *s, int i, double dt) {
  const site_t *u = st + s->up;
  double b = s->bend + 0.12 * sin(wander + i), dx, dy, turn;
  s->tx = s->x; s->ty = s->y;
  if (s->g.kind == K_FERN) {
    s->tx -= 0.9 * s->size * cos(s->aim);
    s->ty -= 0.9 * s->size * sin(s->aim);
  }
  dx = s->tx - u->x; dy = s->ty - u->y;
  s->cx = u->x + dx / 2 - dy * b;
  s->cy = u->y + dy / 2 + dx * b;
  turn = atan2(s->ty - s->cy, s->tx - s->cx) - s->aim;
  turn = atan2(sin(turn), cos(turn));
  s->aim += turn * (1 - exp(-dt / 0.05));
  if (s->g.kind == K_FERN) {             /* its foot stays on the stem */
    s->tx = s->x - 0.9 * s->size * cos(s->aim);
    s->ty = s->y - 0.9 * s->size * sin(s->aim);
  }
}

static void grow(double dt) {
  int i, k, small = shape == SH_WORD || shape == SH_CAMERA;
  flow = fmod(flow + dt * (14 + 90 * in_int) * sound_travel_way, 5120);
  wander = fmod(wander + dt * (0.25 + 0.5 * in_int), 20 * M_PI);
  thump += (in_bass - thump) * (1 - exp(-dt / 0.08));
  regrow += dt;
  if (!ns) sow();
  else if (!small && ((q_section && regrow > 10) || regrow > 75)) {
    /* a new part of the song: they wither from the root outward, and what
       grows after them is of other kinds */
    new_kinds();
    for (i = 0; i < ns; i++) {
      double due = st[i].far / 130 + mix(0, 1.2);
      if (st[i].wait <= 0 && st[i].wilt <= 0 && st[i].life > due) st[i].life = due;
    }
    regrow = 0;
    bomb_new_palette();
  }
  /* a beat is a breath: the flowers swell a little, at once, and a faint
     pulse sets off along the stems.  a bass hit that stands out is a punch:
     the plant swings, one way and then the other, and the pulse is bright */
  punch *= exp(-dt / 0.18);
  if (q_beats || q_accent) {
    double hit = q_accent ? 1 : 0.16 + 0.24 * in_int;
    if (q_accent || punch < 0.1) {       /* not twice for one */
      double kick = (q_accent ? 1 : 0.18) * (small ? 35 : 110);
      swing = -swing;
      for (i = 0; i < ns; i++) {
        double d = kick * swing * (0.7 + 0.3 * sin(3 * i));
        st[i].vx += d;
        st[i].vy += 0.45 * d * sin(st[i].hx * 0.03 + i);
      }
      pulse[next_pulse] = 0;
      pulse_hit[next_pulse] = hit;
      next_pulse = (next_pulse + 1) % PULSES;
    }
    if (hit > punch) punch = hit;
  }
  for (k = 0; k < PULSES; k++) if (pulse[k] >= 0) {
    double was = pulse[k], now = was + PULSE_SPEED * dt;
    for (i = 0; i < ns; i++) if (st[i].far >= was && st[i].far < now &&
                                 st[i].pop < pulse_hit[k]) st[i].pop = pulse_hit[k];
    pulse[k] = now > 500 ? -1 : now;
  }
  {
    double to[3];
    to[0] = in_bass; to[1] = in_mid; to[2] = in_high;
    for (k = 0; k < 3; k++)
      lift[k] += (to[k] - lift[k]) * (1 - exp(-dt / (to[k] > lift[k] ? 0.03 : 0.18)));
  }
  /* a beat also opens a few; a big bass hit opens all the big ones; notes light
     flowers, the higher the note the higher up */
  if (q_beats) for (k = 0; k < 1 + ns / 16; k++) st[rand() % ns].want = 1;
  if (q_accent)
    for (i = 0; i < ns; i++) if (st[i].heavy > 1) st[i].want = 1.1, st[i].glow = 1;
  while (nq > 0) {
    double y = GH * (1 - q[--nq]), best = 1e9;
    int at = 0;
    for (k = 0; k < 6; k++) {
      i = rand() % ns;
      if (fabs(st[i].y - y) < best) best = fabs(st[i].y - y), at = i;
    }
    st[at].glow = 0.7;
  }
  q_beats = q_section = q_accent = 0;

  for (i = 0; i < ns; i++) {
    site_t *s = st + i;
    double to;
    s->pop *= exp(-dt / 0.2);
    s->vx += (-190 * s->sx - 9 * s->vx) * dt;     /* 2 swings a second, dying away */
    s->vy += (-190 * s->sy - 9 * s->vy) * dt;
    s->sx += s->vx * dt;
    s->sy += s->vy * dt;
    if ((s->wait -= dt) > 0) continue;
    if (!s->drawn) draw_petals(s);
    if (s->wilt <= 0 && (s->up < 0 || st[s->up].grown >= 1)) s->grown += dt * (0.8 + in_int) * (small ? 5 : 1);
    if (s->grown > 1) s->grown = 1;
    /* the stem first, then the bloom */
    to = s->grown < 0.8 ? 0 : s->grown < 1 ? 0.1 :
         shape == SH_WORD ? 1 + 0.25 * s->glow + 0.15 * thump :
         s->want * (0.3 + 0.95 * in_int) + 0.3 * s->glow;
    if (shape == SH_CAMERA && inside(s->x, s->y) < 1) to *= 0.15;
    if (shape == SH_VIEW) to *= inside(s->x, s->y) > 0 ? 1.15 : 0.3;
    s->open += (to - s->open) * (1 - exp(-dt / (to > s->open ? 0.12 : 0.4)));
    s->want += (0.7 - s->want) * (1 - exp(-dt / 6));      /* it closes slowly */
    s->glow *= exp(-dt / 0.35);
    s->w += (420 * s->heavy * (0.6 + 1.1 * thump) - s->w) * (1 - exp(-dt / 0.12));
    s->rot += s->spin * dt * (0.3 + 1.6 * in_int + 5 * s->pop) * sound_travel_way;
    s->x = s->hx + (small ? 2 : 7) * sin(wander + s->g.hue) + s->sx;
    s->y = s->hy + (small ? 2 : 6) * cos(wander * 0.8 + 2 * s->g.hue) + s->sy;
  }

  if (shape != SH_WORD) live(dt);       /* a word stays whole */

  for (i = 0; i < ns; i++) {             /* the room it has all round */
    site_t *s = st + i;
    double room = 75;
    for (k = 0; k < ns; k++) if (k != i) {
      double d = hypot(st[k].x - s->x, st[k].y - s->y) + 0.01;
      double e = (d * d + s->w - st[k].w) / (2 * d);
      if (e < room) room = e;
    }
    room *= 1.4;
    if (small && inside(s->x, s->y) > 0) {    /* fills it, cut off at its edge */
      double e = 1.9 * inside(s->x, s->y) + 3;
      if (room > e) room = e;
    }
    if (room < 7) room = 7;
    if (s->g.kind == K_FERN && s->up >= 0) {   /* leaves some stem to hang on */
      double d = 0.55 * hypot(s->x - st[s->up].x, s->y - st[s->up].y);
      if (room > d) room = d;
    }
    s->room += (room - s->room) * 0.2;
    s->size = s->room * s->open * (0.86 + 0.24 * punch + 0.2 * s->pop + 0.2 * (thump - 0.5)) *
              (1 - s->wilt * s->wilt) * (1 - leave * leave);
    s->y += 9 * s->wilt * s->wilt;       /* it droops */
  }
  for (i = 0; i < ns; i++) if (st[i].up >= 0) hang(st + i, i, dt);
}

/* ---- the plant -------------------------------------------------------- */

/* one dab of stem.  the picture is bent as it is drawn (wx, wy), flowers and
   all, so the dab goes where a flower at x, y would */
static void dab(double x, double y, double r, double color, double lit) {
  int ix, iy, x0, x1, y0, y1, v = (int) (70 + wave(color) * (1 - lit) * 0.7 + 185 * lit);
  float rr = (float) (1 / (r * r));
  double bx = x, by = y;
  for (ix = 0; ix < 2; ix++) {
    iy = by < 0 ? 0 : by > GH - 1 ? GH - 1 : (int) by;
    x0 = bx < 0 ? 0 : bx > GW - 1 ? GW - 1 : (int) bx;
    bx = x - wx[iy]; by = y - wy[x0];
  }
  if (bx < -9 || bx > GW + 9 || by < -9 || by > GH + 9 || r < 0.3) return;
  x0 = (int) (bx - r); x1 = (int) (bx + r + 1);
  y0 = (int) (by - r); y1 = (int) (by + r + 1);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > GW - 1) x1 = GW - 1;
  if (y1 > GH - 1) y1 = GH - 1;
  for (iy = y0; iy <= y1; iy++)
    for (ix = x0; ix <= x1; ix++) {
      float dx = ix - (float) bx, dy = iy - (float) by, d = (dx * dx + dy * dy) * rr;
      if (d < 1 && d < vq[iy][ix]) { vq[iy][ix] = d; vv[iy][ix] = (unsigned char) v; }
    }
}

static void draw_stem(const site_t *s, int i) {
  const site_t *u = st + s->up;
  double len = hypot(s->tx - u->x, s->ty - u->y), fat = 1 + 0.45 * thump, k;
  double end = s->grown * (1 - leave);
  int n = (int) (len * 0.8) + 4, j, side = s->bend > 0 ? 1 : -1;
  for (j = 0; j <= n * end; j++) {
    double t = (double) j / n, a = 1 - t;
    double x = a * a * u->x + 2 * a * t * s->cx + t * t * s->tx;
    double y = a * a * u->y + 2 * a * t * s->cy + t * t * s->ty;
    double dir, grown = (end - t) / 0.35, lit = 0;
    int m;
    for (m = 0; m < PULSES; m++) if (pulse[m] >= 0) {     /* a bright bulge */
      double off = (u->far * a + s->far * t - pulse[m]) / 16;
      if (off * off < 4) lit += pulse_hit[m] * (1 - off * off / 4);
    }
    if (lit > 1) lit = 1;
    dab(x, y, fat * (u->thick * a + s->thick * t * 0.8) * (1 + 0.9 * lit),
        7 * j + 90 * s->wait - 2.2 * flow, lit);
    if (grown <= 0) continue;
    if (grown > 1) grown = 1;
    dir = atan2(a * (s->cy - u->y) + t * (s->ty - s->cy), a * (s->cx - u->x) + t * (s->tx - s->cx));
    if (s->tendril && j == n * 45 / 100) {     /* curls up tighter and tighter */
      double px = x, py = y, d = dir - side * 0.7;
      for (k = 0; k < 34 * grown; k++) {
        px += 1.1 * cos(d); py += 1.1 * sin(d);
        d -= side * (0.03 + 0.012 * k) * (1 + 0.25 * sin(1.5 * wander + i));
        dab(px, py, 1.5 - 0.02 * k, 9 * k - 2.2 * flow, lit);
      }
    }
    /* small leaves on either side, held at an angle to the stem */
    if (len > 26 && (j == n * 3 / 10 || j == n * 62 / 100)) {
      double leaf = (5 + 2.2 * s->thick) * grown;
      double d = dir + (j == n * 3 / 10 ? side : -side) * (0.85 + 0.12 * sin(wander + j + i));
      for (k = 0; k < leaf; k += 0.7)
        dab(x + k * cos(d), y + k * sin(d), 0.3 + 0.27 * leaf * sin(M_PI * pow(k / leaf, 0.75)),
            200 + 12 * k + s->g.hue - 2.2 * flow, 0.6 * lit);
    }
  }
}

/* ---- the flowers ------------------------------------------------------ */

/* the color at a, b from the middle of a flower, in its own frame, where 1
   is its size; -1 = not in it */
static float layer_size[4];     /* the outer petals move with the bass, the
                                   inner ones with the treble */
static int petal_at(const site_t *s, float a, float b, float r) {
  const flower_t *g = &s->g;
  float at = 9, th = angle(b, a) + (float) s->rot + (float) g->curl * r;
  int deep = 0;                          /* how many copies down */
  float hue = (float) g->hue, cr = r, cth = th, chue = hue;
  double c;
  int layer = 0, k;
  switch (g->kind) {
  case K_PETALS: {
    /* a fractal: each petal carries a small copy of the whole flower, and
       the heart is a tunnel of the same petals without end */
    float size = (float) s->size, heart = (float) g->heart, n = (float) g->n;
    float tun = (float) g->tun;
    int d, tunnel = 0;
    deep = 0;
    for (d = 0; d < 4; d++) {
      float hit = 9, p, c0, m, u, v;
      int on = 0;
      if (r < heart) {
        float l = lg2(r / heart + 1e-4f) * tun + (float) flow / 128;
        k = (int) floorf(l);
        r = pw2((l - k) / tun);
        th += 0.4f * (k & 3);
        hue += (k & 3) * (float) g->step + 90;
        tunnel = 1;
        if (size * heart < 5) return wave(hue + 200 * r - 2 * flow);
      }
      for (k = g->layers - 1; k >= 0; k--) {         /* the topmost layer it is in */
        float f = s->edge[k][(int) (th * 40.743665f + 10240) & 255] * layer_size[k];
        if (f > 0.03f && r < 1.1f * f) { hit = r / f; on = k; if (hit < 1) break; }
      }
      if (hit >= 1.1f) {
        if (tunnel) return wave(hue + 200 * r - 2 * flow) / 3;
        break;                           /* a miss: the petal under it shows */
      }
      at = hit; layer = on; cr = r; cth = th; chue = hue; deep = d + tunnel;
      if (at > 0.9f) break;
      p = th + on * 3.1415927f / n;
      p -= floorf(p * n / 6.2831853f + 0.5f) * 6.2831853f / n;
      c0 = 0.6f * (1 - on * 0.8f / g->layers);
      m = c0 * sn(3.1415927f / n) * 0.95f;
      if (m > 0.36f) m = 0.36f;
      m *= 0.75f + 0.5f * (float) lift[2] + 0.25f * (float) s->pop;
      if (size * m < 4.5f) break;
      u = r * cs(p) - c0; v = r * sn(p);
      if (u * u + v * v > m * m) break;
      size *= m;
      r = sqrtf(u * u + v * v) / m;
      th = angle(v, u) - 2 * (float) s->rot * (d & 1 ? -1 : 1);
      hue += 1.6f * (float) g->step;
    }
    r = cr; th = cth;
    break;
  }
  case K_SPIRAL: {                       /* petals wound round and round */
    float turn = 4.5f * sqrtf(r) + th / 6.2831853f;
    at = r / (0.85f + 0.12f * cs(th * g->n));
    layer = (int) floorf(2 * turn) & 1;
    if (at < 1 && turn - floorf(turn) < 0.14f) return 0;
    break;
  }
  case K_CLUSTER: {                      /* little ones, set like seeds */
    int m = 9 + g->n;
    float best = 9;
    for (k = 0; k < m; k++) {
      float dx = a - s->seed[k][0], dy = b - s->seed[k][1], d = dx * dx + dy * dy;
      if (d < best) best = d, layer = k;
    }
    at = 1.05f * sqrtf(best * m);
    break;
  }
  default: {                             /* a fern: each leaflet is a fern */
    float u = (a + 1) / 2, v = b / 2, size = 2 * (float) s->size;
    int d;
    for (d = 0; d < 3; d++) {
      float h = fabsf(v), base, len, du, m = 8;
      if (u <= 0 || u >= 1) break;
      if (h * size < 0.7f) { at = 0.4f; break; }     /* its rib */
      base = (floorf((u - 0.75f * h) * m) + 0.5f) / m;
      if (base < 0) break;
      len = 0.62f * (1 - base) * (base < 0.2f ? 0.4f + 3 * base : 1);
      du = u - base;
      u = (0.6f * du + 0.8f * h) / len;
      v = (-0.8f * du + 0.6f * h) / len;
      size *= len;
      layer = d + 1;
      if (size < 7 || d == 2) {          /* small enough to be a plain leaf */
        if (u > 0 && u < 1) at = fabsf(v) / (0.62f * sqrtf(u) * (1 - u) + 0.03f);
        break;
      }
    }
    th = u; 
  }
  }
  if (at >= 1.1f) return -1;
  if (at > 0.9f) return 0;               /* an outline, always dark */
  c = chue + layer * g->step - flow + 130 * s->glow + 70 * s->pop;
  if (deep) c += 110 * r;                /* small: plain bands */
  else switch (g->deco) {
  case D_RADIAL: c += 330 * r; break;
  case D_VEINS:  c += 90 * r + 70 * cs(th * g->n * 3); break;
  case D_SPOTS:  c += 60 * r + (sn(r * 26) * cs(th * g->n * 1.5f) > 0.45f ? 160 : 0); break;
  default:       c += at > 0.68f ? 150 : 50 * r;
  }
  k = wave(c);
  return k < 45 ? 45 : k;
}

/* the ground: a Julia set that keeps turning into others.  worked out at half
   size and smoothed */
static float ju[GH / 2 + 2][GW / 2 + 2];
static void draw_ground(void) {
  float way = (float) (0.5 * wander), size = 0.0145f;
  float rad = 0.76f + 0.05f * (float) (thump - 0.5);
  float cr = rad * cosf(way), ci = rad * sinf(way);
  float co = size * cosf((float) (0.2 * wander)), si = size * sinf((float) (0.2 * wander));
  int x, y, i;
  /* it is the same turned upside down, so half of it is enough */
  for (y = 0; y <= GH / 4; y++) {
    for (x = 0; x <= GW / 2; x++) {
      float px = x - GW / 4.0f, py = y - GH / 4.0f;
      float a = px * co - py * si, b = px * si + py * co, a2 = a * a, b2 = b * b, trap = 9;
      for (i = 0; i < 16 && a2 + b2 < 30; i++) {
        b = 2 * a * b + ci; a = a2 - b2 + cr;
        a2 = a * a; b2 = b * b;
        if (a2 + b2 < trap) trap = a2 + b2;
      }
      ju[y][x] = (i < 16 ? i + 1 - lg2(0.5f * lg2(a2 + b2)) : 16) * 22 + 160 * sqrtf(trap);
      ju[GH / 2 - y][GW / 2 - x] = ju[y][x];
    }
    ju[y][GW / 2 + 1] = ju[y][GW / 2];
    ju[GH / 2 - y][GW / 2 + 1] = ju[GH / 2 - y][GW / 2];
  }
  memcpy(ju[GH / 2 + 1], ju[GH / 2], sizeof ju[0]);
}
static float ground_zoom = 1;            /* it jumps nearer on a beat */
static float ground_at(float x, float y) {
  int ix, iy;
  float fx, fy;
  x = GW / 2 + (x - GW / 2) * ground_zoom;
  y = GH / 2 + (y - GH / 2) * ground_zoom;
  x = x < 0 ? 0 : x > GW - 1 ? GW / 2 - 0.5f : x / 2;
  y = y < 0 ? 0 : y > GH - 1 ? GH / 2 - 0.5f : y / 2;
  ix = (int) x; iy = (int) y; fx = x - ix; fy = y - iy;
  return (ju[iy][ix] * (1 - fx) + ju[iy][ix + 1] * fx) * (1 - fy) +
         (ju[iy + 1][ix] * (1 - fx) + ju[iy + 1][ix + 1] * fx) * fy;
}

/* one bin of pixels.  only the few nearest sites can matter in it */
static void draw_bin(int bx, int by, image8_t *fb, const float ca[], const float sa[]) {
  int near[NEAR], nn = 0, owners = 0, x, y, i, k, j, small = shape == SH_WORD || shape == SH_CAMERA;
  int rival[NEAR][NEAR], nr[NEAR];
  float shift = (float) (1.5 * flow), lum = (0.4f + 0.2f * (float) punch) * (small ? 0.5f : 1);
  float nd[NEAR], inv[NEAR][NEAR], sx[NEAR], sy[NEAR], sw[NEAR];
  float mx = bx + BIN / 2 + wx[by + BIN / 2], my = by + BIN / 2 + wy[bx + BIN / 2];
  for (i = 0; i < ns; i++) {
    float dx = (float) st[i].x - mx, dy = (float) st[i].y - my;
    float d = dx * dx + dy * dy - (float) st[i].w;
    if (nn == NEAR && d >= nd[nn - 1]) continue;
    for (k = nn < NEAR ? nn++ : nn - 1; k > 0 && nd[k - 1] > d; k--)
      nd[k] = nd[k - 1], near[k] = near[k - 1];
    nd[k] = d; near[k] = i;
  }
  for (i = 0; i < nn; i++) {
    sx[i] = (float) st[near[i]].x; sy[i] = (float) st[near[i]].y; sw[i] = (float) st[near[i]].w;
  }
  for (i = 0; i < nn; i++)
    for (k = 0; k < nn; k++) {
      float dx = sx[i] - sx[k], dy = sy[i] - sy[k];
      inv[i][k] = 0.5f / (0.01f + sqrtf(dx * dx + dy * dy));
    }
  /* further than this behind the nearest, it owns no pixel here */
  for (k = 0; k < nn; k++) if (!k || (nd[k] - nd[0]) * inv[0][k] < 13) owners = k + 1;
  /* and one that far behind an owner can't come near it either */
  for (i = 0; i < owners; i++)
    for (k = nr[i] = 0; k < nn; k++)
      if (k != i && (nd[k] - nd[i]) * inv[i][k] < 14) rival[i][nr[i]++] = k;

  for (y = by; y < by + BIN; y++) {
    unsigned char *out = fb->p + y * fb->stride;
    for (x = bx; x < bx + BIN; x++) {
      float px = x + wx[y], py = y + wy[x], best = 1e9f, dx, dy, r2, size, ix = 0;
      int own = 0, v = -1;
      const site_t *s;
      for (k = 0; k < owners; k++) {
        float ex = px - sx[k], ey = py - sy[k], d = ex * ex + ey * ey - sw[k];
        if (d < best) best = d, own = k;
      }
      s = st + near[own];
      dx = px - sx[own]; dy = py - sy[own];
      r2 = dx * dx + dy * dy;
      size = (float) s->size;
      if (shape) ix = inside(px, py);
      if (size > 1.5f && r2 < 1.5f * size * size) {
        float e = small ? ix : 1e9f;     /* how far to the cell's edge, or the shape's */
        for (j = 0; j < nr[own] && e > 0.6f; j++) {
          float ex, ey, gap;
          k = rival[own][j];
          ex = px - sx[k]; ey = py - sy[k];
          gap = (ex * ex + ey * ey - sw[k] - best) * inv[own][k];
          if (gap < e) e = gap;
        }
        if (e > 0.6f) {
          float a = (ca[near[own]] * dx + sa[near[own]] * dy) / size;
          float b = (ca[near[own]] * dy - sa[near[own]] * dx) / size;
          float r;
          if (s->g.kind != K_FERN) b *= (float) s->g.squash;
          r = sqrtf(a * a + b * b);
          if (r < 1.25f) v = petal_at(s, a, b, r);
        }
      }
      if (v < 0) {
        if (vq[y][x] < 1)                /* a stem, rounded; dim outside the camera's shape */
          v = (int) (vv[y][x] * (1 - 0.75f * vq[y][x]) * (shape == SH_CAMERA && ix < 0 ? 0.35f : 1));
        else if (small && ix > 0)        /* the shape's own ground glows */
          v = ix < 1.5f ? 0 : (int) ((62 + wave(7 * ix - 1.5 * flow) / 5) * (1 - leave));
        else
          v = (int) (wave(ground_at(px, py) - shift) * lum);
      }
      if (s->wilt > 0 && v > 0 && r2 < 1.5f * size * size)
        v = (int) (v * (1 - 0.75f * (float) s->wilt));
      out[x] = (unsigned char) (v < 0 ? 0 : v > 255 ? 255 : v);
    }
  }
}

static void draw_garden(image8_t *fb) {
  float ca[MAXS], sa[MAXS];
  int i, x, y;
  if (!sines[1]) for (i = 0; i < 1024; i++) sines[i] = (float) sin(i * M_PI / 512);
  for (y = 0; y < GH; y++)
    wx[y] = (float) (4 * sin(y * 0.052 + 0.5 * wander) + 2 * sin(y * 0.13 - wander));
  for (x = 0; x < GW; x++)
    wy[x] = (float) (4 * sin(x * 0.043 - 0.4 * wander) + 2 * sin(x * 0.11 + wander));
  for (y = 0; y < GH; y++) for (x = 0; x < GW; x++) vq[y][x] = 9;
  for (i = 0; i < 4; i++)
    layer_size[i] = (float) (1 + (i ? 0.55 : 0.2) * (lift[i > 2 ? 2 : i] - 0.5));
  for (i = 0; i < ns; i++) {
    double turn = st[i].g.kind == K_FERN ? st[i].aim : st[i].tilt;
    ca[i] = (float) cos(turn); sa[i] = (float) sin(turn);
    if (st[i].g.kind == K_CLUSTER)
      for (x = 0; x < 9 + st[i].g.n; x++) {
        double z = 0.86 * sqrt((x + 0.5) / (9 + st[i].g.n)), t = x * 2.39996 + st[i].rot;
        st[i].seed[x][0] = (float) (z * cos(t));
        st[i].seed[x][1] = (float) (z * sin(t));
      }
    if (st[i].up >= 0 && st[i].wait <= 0 && st[i].grown > 0.03) draw_stem(st + i, i);
  }
  ground_zoom = (float) (1 - 0.13 * punch);
  draw_ground();
  for (y = 0; y < GH; y += BIN)
    for (x = 0; x < GW; x += BIN) draw_bin(x, y, fb, ca, sa);
}

void step_rule_garden(int frame, rule_t *p, image8_t *fb) {
  unstepped = 0;
  look_for_shape();
  grow(STEP);
  draw_garden(fb);
}

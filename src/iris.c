/* iris.c: a kaleidoscope tunnel driven by the listening analysis.

   The picture lives in one mirrored wedge, kept in polar coordinates
   (radius by angle) out to the window's corners, and is fed back into
   itself each step through a zoom (a radial shift) and a twist (an angular
   shift, mirrored at the wedge's edges), so everything streams outward
   and melts.  The window shows the wedge folded around the centre.

   Notes and drum hits are dropped in as sparks: the pitch class sets the
   angle inside the wedge, the octave (or, for drums, chance) the radius,
   the strength the size.  Beats add rings.  Loudness sets how fast you
   fall, tone sets the twist, and every 16 beats or on a new section the
   scene changes (folds, flow, twist, spark style, trails, palette).

   It renders at IRIS_W x IRIS_H, above bomb's 320x200, and the SDL layer
   shows that buffer directly; a 320x200 copy goes into bomb's frame
   buffer for everything else that reads it. */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "defs.h"
#include "bomb.h"
#include "analysis.h"
#include "iris.h"
#include "liquid.h"

int iris_w = IRIS_DEFAULT_W, iris_h = IRIS_DEFAULT_H;

#define NR 512                           /* radial cells, centre to corner */
#define NU 384                           /* angular cells across the wedge */

static unsigned char *cur = 0;           /* the window picture */
static float *pol = 0, *pnx = 0;         /* the wedge, NR x NU */
/* per window pixel: its place in the wedge.  the cell, and how far it is
   on toward the next one, outward and across */
static float *tab_r = 0;
static int *cell = 0;
static float *part_r = 0, *part_u = 0;
static float *tab_t = 0;                 /* per window pixel: its angle */
static float src_r[NR], src_u[NU];       /* per step: where each cell pulls from */
static float side[NU];                   /* 1 at one edge of the wedge .. -1 */
static double rfar, dr;                  /* corner radius, radius per cell */
static int fold_n = 0;                   /* folds in the table */
static double zoom_dir = 1;              /* 1 falls in, -1 flows back out */
/* a scene: what changes every 16 beats (about a phrase) so Iris doesn't
   settle into the same rings */
static int scene_fold = 5, scene_style = 0, beats_in_scene = 0;
static double scene_twist = 1, scene_trail = 0.98;
static double in_pitch = 0.5;
static int drum_wait = 0;                /* steps until the next drum spark */
void bomb_new_palette(void);
static double pulse = 0;                 /* zoom pulse from beats */
extern double warp_zoom, warp_rot, warp_amt, warp_echo;   /* sound_dest.c */
extern double sound_travel_way;                           /* and there */
static unsigned seed = 12345;

/* events gathered from the sound frame until the next step */
#define MAXQ 32
static struct { double pitch, vel; } q[MAXQ];
static int nq = 0, q_beats = 0, q_sections = 0, q_onsets = 0;
static int unstepped = 0;                /* frames heard since the last step */
#define HIDDEN 160                       /* so many: it isn't showing */
static double in_int = 0, in_den = 0, in_bri = 0.5, in_bass = 0;

static unsigned rnd(void) {
  seed = seed * 1103515245u + 12345u;
  return seed >> 16;
}
static double rnd01(void) { return (rnd() % 10000) / 10000.0; }

static int ensure(void) {
  size_t n = (size_t) iris_w * iris_h;
  if (cur) return 1;
  cur = calloc(n, 1);
  pol = calloc(NR * NU, sizeof(float));
  pnx = calloc(NR * NU, sizeof(float));
  tab_r = malloc(n * sizeof(float));
  cell = malloc(n * sizeof(int));
  part_r = malloc(n * sizeof(float));
  part_u = malloc(n * sizeof(float));
  tab_t = malloc(n * sizeof(float));
  if (!cur || !pol || !pnx || !tab_r || !cell || !part_r || !part_u || !tab_t) {
    free(cur); free(pol); free(pnx); free(tab_r); free(tab_t);
    free(cell); free(part_r); free(part_u);
    cur = 0; pol = pnx = tab_r = part_r = part_u = tab_t = 0; cell = 0;
    return 0;
  }
  { int iu; for (iu = 0; iu < NU; iu++) side[iu] = (float) cos(M_PI * iu / (NU - 1)); }
  rfar = sqrt((double) iris_w * iris_w + (double) iris_h * iris_h) / 2.0;
  dr = rfar / (NR - 1);
  {
    /* radius and angle of each pixel, once: a fold change only refolds */
    int x, y;
    double cx = iris_w / 2.0, cy = iris_h / 2.0;
    for (y = 0; y < iris_h; y++)
      for (x = 0; x < iris_w; x++) {
        double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
        tab_r[y * iris_w + x] = (float) (sqrt(dx * dx + dy * dy) / dr);
        tab_t[y * iris_w + x] = (float) (atan2(dy, dx) + M_PI);   /* 0..2pi */
      }
  }
  return 1;
}

/* folds the angle t (radians, any value) into the wedge: 0..1 across it */
static double fold_u(double t, double half) {
  double v = fmod(t / half, 2.0);
  if (v < 0) v += 2.0;
  return v > 1.0 ? 2.0 - v : v;
}

static void build_fold(int n) {
  int i, total = iris_w * iris_h;
  float k = (float) (n / M_PI);          /* angle -> wedge widths */
  for (i = 0; i < total; i++) {
    /* the same fold as fold_u, for angles already 0..2pi */
    float v = tab_t[i] * k, rr = tab_r[i];
    int r0, u0;
    v -= 2.0f * (int) (v * 0.5f);
    if (v > 1.0f) v = 2.0f - v;
    v *= NU - 1;
    if (rr >= NR - 1.001f) rr = NR - 1.001f;
    if (v >= NU - 1.001f) v = NU - 1.001f;
    r0 = (int) rr; u0 = (int) v;
    cell[i] = r0 * NU + u0;
    part_r[i] = rr - r0; part_u[i] = v - u0;
  }
  fold_n = n;
}

void iris_listen(const analysis_t *a, int beats) {
  int i;
  in_int = a->intensity;
  in_den = a->density;
  in_bri = a->brightness;
  in_bass = a->bass;
  in_pitch = a->pitch;
  if (++unstepped > HIDDEN) {   /* another view is up: when iris is back, a
                                   whole scene is ahead of it */
    unstepped = HIDDEN;
    nq = q_beats = q_sections = q_onsets = 0;
    beats_in_scene = 0;
    return;
  }
  for (i = 0; i < a->n_notes && nq < MAXQ; i++, nq++) {
    q[nq].pitch = a->notes[i].pitch;
    q[nq].vel = a->notes[i].vel;
  }
  q_beats += beats;
  q_sections += a->section;
  q_onsets += a->onset;
}

static void plot(int ir, int iu, double v) {
  float *p = pol + ir * NU + iu;
  if (v > *p) *p = (float) v;
}

/* a soft disc at radius rho and wedge position u (0..1), drawn in the
   wedge's polar cells so it is round on screen */
static void disc(double rho, double u, double rad, int heat) {
  double half = M_PI / fold_n, t = u * half;
  double px = rho * cos(t), py = rho * sin(t);
  int r0 = (int) ((rho - rad) / dr), r1 = (int) ((rho + rad) / dr) + 1;
  int ir, iu, u0, u1;
  if (r0 < 0) r0 = 0;
  if (r1 > NR - 1) r1 = NR - 1;
  if (rad >= rho) { u0 = 0; u1 = NU - 1; }
  else {
    double span = asin(rad / rho) / half;
    u0 = (int) ((u - span) * (NU - 1)); u1 = (int) ((u + span) * (NU - 1)) + 1;
    if (u0 < 0) u0 = 0;
    if (u1 > NU - 1) u1 = NU - 1;
  }
  for (ir = r0; ir <= r1; ir++) {
    double r = ir * dr;
    for (iu = u0; iu <= u1; iu++) {
      double tt = (double) iu / (NU - 1) * half;
      double ddx = r * cos(tt) - px, ddy = r * sin(tt) - py;
      double d = (ddx * ddx + ddy * ddy) / (rad * rad);
      if (d < 1) plot(ir, iu, heat * (1 - d * d));
    }
  }
}

/* a ring all the way round: a band of radius in every column */
static void ring(double rad, double width, int heat) {
  int r0 = (int) ((rad - width) / dr), r1 = (int) ((rad + width) / dr) + 1;
  int ir, iu;
  if (r0 < 0) r0 = 0;
  if (r1 > NR - 1) r1 = NR - 1;
  for (ir = r0; ir <= r1; ir++) {
    double d = (ir * dr - rad) / width, v = heat * (1 - d * d);
    if (v <= 0) continue;
    for (iu = 0; iu < NU; iu++) plot(ir, iu, v);
  }
}

/* rho: the spark's radius in pixels */
static void spark_at(double rho, double cls, double vel) {
  double base = (iris_h < iris_w ? iris_h : iris_w) / 2.0;
  double size = base * (0.02 + 0.04 * vel);
  int heat = 150 + (int) (100 * vel), k;
  switch (scene_style) {
  case 1:                                      /* rays: a streak outward */
    for (k = 0; k < 8; k++) disc(rho + k * size, cls, size * (1 - k / 10.0), heat);
    break;
  case 2:                                      /* arcs across the wedge */
    for (k = -3; k <= 3; k++) {
      double du = k * size * 0.8 / (rho > 1 ? rho : 1) / (M_PI / fold_n);
      double uu = cls + du;
      if (uu >= 0 && uu <= 1) disc(rho, uu, size * 0.6, heat);
    }
    break;
  default:                                     /* dots */
    disc(rho, cls, size, heat);
  }
  if (vel > 0.7) ring(rho, size * 0.35, 200);
}

static double pitch_class(double pitch) {
  int midi = (int) (pitch * 60 + 0.5);
  return (midi % 12) / 11.0;
}

/* notes: pitch class sets the angle, octave the radius, out to the corners */
static void spark(double pitch, double vel) {
  int midi = (int) (pitch * 60 + 0.5);
  double oct = (midi / 12) / 5.0;
  spark_at(rfar * (0.12 + 0.8 * oct), pitch_class(pitch), vel);
}

static void new_scene(void) {
  scene_fold = 3 + (int) (rnd() % 6);
  scene_style = (int) (rnd() % 3);
  scene_twist = rnd() % 2 ? 1 : -1;
  scene_trail = 0.97 + (rnd() % 20) / 1000.0;  /* shorter to longer trails */
  if (rnd() % 3 == 0) zoom_dir = -zoom_dir;   /* now and then, flow back */
  beats_in_scene = 0;
  bomb_new_palette();
}

void step_rule_iris(int frame, rule_t *p, image8_t *fb) {
  int x, y, i, n, ir, iu;
  double base;
  double zoom, twist, half, decay;
  float *t, fu[NU], p0[NU], p1[NU], p2[NU], p3[NU];
  int at[NU];
  unstepped = 0;
  if (!ensure()) return;
  base = (iris_h < iris_w ? iris_h : iris_w) / 2.0;

  /* a new scene every 16 beats, or on a new section */
  beats_in_scene += q_beats;
  if (beats_in_scene >= 16 || q_sections) new_scene();
  /* the scene's fold count, one more when the playing is busy */
  n = scene_fold + (in_den > 0.6);
  if (n != fold_n) build_fold(n);
  half = M_PI / fold_n;
  if (q_beats) pulse += 0.012 + 0.012 * in_bass;
  pulse *= 0.85;

  zoom = 1.0 + sound_travel_way * zoom_dir * (0.004 + 0.012 * in_int * in_int) + pulse;
  twist = sound_travel_way * scene_twist * (0.002 + 0.008 * in_bri);
  decay = scene_trail + 0.01 * in_int;      /* loud music: longer trails */
  /* the warp styles (F3) act on iris's own feedback: flow falls faster,
     spiral turns more, smear and the rest lengthen the trails, liquid
     ripples the wedge (below) */
  zoom += zoom_dir * 0.01 * warp_zoom;
  twist += 0.01 * warp_rot;
  decay += 0.012 * warp_echo;
  if (decay > 0.995) decay = 0.995;

  /* where each cell pulls from: radius / zoom, angle - twist folded back
     into the wedge (zoom and twist are uniform, so these separate) */
  for (ir = 0; ir < NR; ir++) {
    double s = ir / zoom;
    src_r[ir] = (float) (s > NR - 1.001 ? NR - 1.001 : s);
  }
  for (iu = 0; iu < NU; iu++) {
    double s = fold_u((double) iu / (NU - 1) * half - twist, half) * (NU - 1);
    src_u[iu] = (float) (s > NU - 1.001 ? NU - 1.001 : s);
  }
  for (ir = 0; ir < NR; ir++) {
    int r0 = (int) src_r[ir];
    float fr = src_r[ir] - r0;
    const float *a0 = pol + r0 * NU, *a1 = a0 + NU;
    float *o = pnx + ir * NU;
    /* liquid: each ring of cells slides sideways a little, in a wave; or
       in and out, for its rings; or, for its pools, the two sides of the
       wedge slide opposite ways */
    float off = 0, pools = 0;
    if (warp_amt > 0.01) {
      const double *w = liquid_now.is.w, c = liquid_now.clock * 1.5;
      double p = ir * 0.06 / (liquid_now.size > 0 ? liquid_now.size : 1);
      double in = 4.0 * warp_amt * w[LIQ_RINGS] * sin(p - c) * ir / (ir + 30.0);
      double s = src_r[ir] + in;
      s = s < 0 ? 0 : s > NR - 1.001 ? NR - 1.001 : s;
      off = (float) (6.0 * warp_amt * w[LIQ_WAVES] * sin(p + c));
      pools = (float) (9.0 * warp_amt * w[LIQ_POOLS] * liquid_now.way * sin(p * 0.6 + c * 0.3));
      r0 = (int) s; fr = (float) (s - r0);
      a0 = pol + r0 * NU; a1 = a0 + NU;
    }
    /* (places, then the cells there, then the sums: apart, the compiler
       can do several at once) */
    for (iu = 0; iu < NU; iu++) {
      float su = src_u[iu] + off + pools * side[iu];
      su = su < 0 ? -su : su;                     /* mirrored at the edges */
      su = su > NU - 1.001f ? 2 * (NU - 1.001f) - su : su;
      su = su < 0 ? 0 : su;
      at[iu] = (int) su;
      fu[iu] = su - at[iu];
    }
    for (iu = 0; iu < NU; iu++) {
      int u0 = at[iu];
      p0[iu] = a0[u0]; p1[iu] = a0[u0 + 1];
      p2[iu] = a1[u0]; p3[iu] = a1[u0 + 1];
    }
    for (iu = 0; iu < NU; iu++) {
      float v = (p0[iu] * (1 - fu[iu]) + p1[iu] * fu[iu]) * (1 - fr)
              + (p2[iu] * (1 - fu[iu]) + p3[iu] * fu[iu]) * fr;
      o[iu] = (float) (v * decay);
    }
  }
  t = pol; pol = pnx; pnx = t;

  /* sparks and rings from the music, all the way out */
  for (i = 0; i < nq; i++) spark(q[i].pitch, q[i].vel);
  if (q_beats) ring(rfar * (0.2 + 0.7 * rnd01()), base * 0.02, 230);
  /* drum hits drop sparks too (notes are rare in dense mixes): angle from
     the current pitch, radius by chance, at most about 5 a second */
  if (drum_wait > 0) drum_wait--;
  if (q_onsets && !drum_wait) {
    spark_at(rfar * (0.15 + 0.8 * rnd01()), pitch_class(in_pitch), 0.45);
    drum_wait = 6;
  }
  /* a faint flicker in the middle, so the tunnel is never empty */
  disc(0, 0, base * (0.015 + 0.02 * in_int), 50 + (int) (rnd() % 40));
  nq = q_beats = q_sections = q_onsets = 0;

  /* the window: each pixel reads its folded place in the wedge */
  for (i = 0; i < iris_w * iris_h; i += n) {
    const float *pr = part_r + i, *pu = part_u + i;
    const int *c = cell + i;
    unsigned char *out = cur + i;
    n = iris_w * iris_h - i;
    if (n > NU) n = NU;
    for (x = 0; x < n; x++) {
      const float *a = pol + c[x];
      p0[x] = a[0]; p1[x] = a[1]; p2[x] = a[NU]; p3[x] = a[NU + 1];
    }
    for (x = 0; x < n; x++) {
      float v = (p0[x] * (1 - pu[x]) + p1[x] * pu[x]) * (1 - pr[x])
              + (p2[x] * (1 - pu[x]) + p3[x] * pu[x]) * pr[x];
      out[x] = (unsigned char) (int) (v > 255 ? 255 : v);
    }
  }

  /* a 320x200 copy for the rest of bomb */
  for (y = 0; y < fb->height; y++) {
    unsigned char *src = cur + (y * iris_h / fb->height) * iris_w;
    unsigned char *dst = fb->p + y * fb->stride;
    for (x = 0; x < fb->width; x++)
      dst[x] = src[x * iris_w / fb->width];
  }
}

const unsigned char *iris_pixels(void) { return cur; }

/* the camera picture or word, pressed in at the middle: the slice under
   the wedge is copied in, so it shows as a kaleidoscope of the image */
void iris_imprint(const unsigned char *img, int w, int h, double strength) {
  double size = (iris_h < iris_w ? iris_h : iris_w) / 3.0, half;
  int ir, iu;
  if (!pol || !img || !fold_n) return;
  half = M_PI / fold_n;
  for (ir = 0; ir * dr < size / 2 && ir < NR; ir++)
    for (iu = 0; iu < NU; iu++) {
      double r = ir * dr, tt = (double) iu / (NU - 1) * half;
      int sx = (int) ((r * cos(tt) + size / 2) / size * w);
      int sy = (int) ((r * sin(tt) + size / 2) / size * h);
      if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
      plot(ir, iu, img[sy * w + sx] * strength);
    }
}

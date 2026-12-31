/* the mirrors and the tunnel (fx.c) */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fx.h"

static analysis_t a;
static void music(double intensity) {
  memset(&a, 0, sizeof a);
  a.intensity = intensity; a.tempo = 0.5;
  a.bass_att = a.mid_att = 0.5;
}
static void run(fx_t *f, double secs, double way, int dark) {
  int i;
  for (i = 0; i < secs * 80; i++) {
    fx_step(f, &a, way, dark, 1 / 80.0);
    if (fx_keep(f)) fx_kept(f);
  }
}
static double cross(const fx_vertex_t *p, const fx_vertex_t *q, double x, double y) {
  return (q->x - p->x) * (y - p->y) - (q->y - p->y) * (x - p->x);
}

/* the slices cover the window, show only the picture, and meet as mirror
   images, however they turn */
static void test_mirrors_cover(void) {
  static const double cx[] = { 0, 320, 0, 320, 160 }, cy[] = { 0, 0, 200, 200, 0 };
  static fx_vertex_t v[FX_MIRROR_VERTS];
  fx_t f;
  int t, i, k, n;
  memset(&f, 0, sizeof f);
  music(0.8);
  for (t = 0; t < 400; t++) {
    a.bass_att = (t % 7) / 6.0;
    f.folds = 3 + t % 10;
    f.tunnel = t / 100 % 2;
    run(&f, 0.3, t % 50 < 25 ? 1 : -1, 0);
    n = fx_mirrors(&f, f.now, v);
    assert(n == f.now * 6 && n <= FX_MIRROR_VERTS);
    for (i = 0; i < n; i++)
      assert(v[i].u >= 0 && v[i].u <= 1 && v[i].v >= 0 && v[i].v <= 1);
    for (i = 0; i < n; i += 3) {          /* each edge is shared with the next */
      const fx_vertex_t *p = v + i + 2, *q = v + (i + 4) % n;
      assert(fabs(p->x - q->x) < 0.01 && fabs(p->y - q->y) < 0.01);
      assert(fabs(p->u - q->u) < 1e-4 && fabs(p->v - q->v) < 1e-4);
    }
    for (k = 0; k < 5; k++) {
      int in = 0;
      for (i = 0; i < n; i += 3)
        in |= cross(v + i, v + i + 1, cx[k], cy[k]) >= -0.1 &&
              cross(v + i + 1, v + i + 2, cx[k], cy[k]) >= -0.1 &&
              cross(v + i + 2, v + i, cx[k], cy[k]) >= -0.1;
      assert(in);
    }
  }
  puts("PASS mirrors_cover");
}

/* they fade in and out, and one number of folds into the next */
static void test_fades(void) {
  fx_t f;
  memset(&f, 0, sizeof f);
  music(0.5);
  f.folds = 6; f.tunnel = 1;
  run(&f, 0.3, 1, 0);
  assert(f.mirrors_open > 0.2 && f.mirrors_open < 0.5 && f.now == 6 && f.turned == 1);
  assert(f.tunnel_open > 0.2 && f.tunnel_open < 0.5);
  run(&f, 1, 1, 0);
  assert(f.mirrors_open == 1 && f.tunnel_open == 1);
  f.folds = 4;
  run(&f, 0.2, 1, 0);
  assert(f.was == 6 && f.now == 4 && f.turned > 0 && f.turned < 0.5);
  run(&f, 1, 1, 0);
  assert(f.turned == 1);
  f.folds = f.tunnel = 0;
  run(&f, 0.3, 1, 0);
  assert(f.now == 4 && f.mirrors_open > 0.4 && f.tunnel_open > 0.4);
  run(&f, 1, 1, 0);
  assert(f.mirrors_open == 0 && f.tunnel_open == 0);
  puts("PASS fades");
}

/* outward the past always covers the window; inward the live picture shows
   round its rim.  bass drives it, silence all but stops it */
static double travel(double bass, double loud, int way) {
  fx_t f;
  double sum = 0, was;
  int i;
  memset(&f, 0, sizeof f);
  music(loud);
  a.bass_att = bass;
  f.tunnel = way;
  run(&f, 2, 1, 0);
  for (i = 0; i < 400; i++) {
    was = f.depth;
    fx_step(&f, &a, 1, 0, 1 / 80.0);
    sum += f.depth - was;
    if (fx_keep(&f)) fx_kept(&f);
  }
  return sum;
}
static void test_tunnel(void) {
  static fx_vertex_t v[FX_GRID_VERTS], w[FX_GRID_VERTS];
  fx_t f;
  int i, mid = FX_NY / 2 * (FX_NX + 1) + FX_NX / 2;
  assert(travel(0.9, 0.8, 1) > 1.5 * travel(0.3, 0.8, 1));
  assert(travel(0.5, 0.8, -1) < -1);
  assert(travel(0.5, 0, 1) > 0 && travel(0.5, 0, 1) < 0.25 * travel(0.5, 0.8, 1));
  memset(&f, 0, sizeof f);
  music(0.8);
  f.tunnel = 1;
  for (i = 0; i < 8000; i++) {
    fx_step(&f, &a, 1, 0, 1 / 80.0);
    assert(f.depth >= 0 && f.depth < FX_STEP + 0.1);
    /* big enough to cover the window as it turns */
    assert(exp(f.depth) >= cos(f.angle) + 1.6 * fabs(sin(f.angle)) - 1e-3);
    if (fx_keep(&f)) fx_kept(&f);
  }
  fx_past(&f, v); fx_live(&f, w);
  assert(v[0].alpha == 1 && v[mid].alpha == 1);
  assert(w[0].alpha == 0 && w[mid].alpha == 1 && w[0].x > 40);
  f.tunnel = -1;
  run(&f, 3, 1, 0);
  fx_past(&f, v); fx_live(&f, w);
  assert(v[0].alpha == 0 && v[mid].alpha == 1 && w[mid].alpha == 0);
  puts("PASS tunnel");
}

/* a bass hit that turns it round doesn't make it jump, and black is black */
static void test_turns_and_dark(void) {
  fx_t f;
  double was, out;
  int i, turned = 0;
  memset(&f, 0, sizeof f);
  music(0.8);
  f.tunnel = 1;
  run(&f, 2.2, 1, 0);
  for (i = 0; i < 400; i++) {
    was = f.depth; out = f.out;
    fx_step(&f, &a, -1, 0, 1 / 80.0);
    assert(fabs(f.depth - was) < 0.05 && fabs(f.out - out) < 0.03);
    if (f.depth < 0) turned = 1;
    if (fx_keep(&f)) fx_kept(&f);
  }
  assert(turned && f.out == 0);
  run(&f, 0.4, 1, 1);
  assert(f.tunnel_open == 0);
  puts("PASS turns_and_dark");
}

static int one(void) { return 500; }
static void test_auto(void) {
  fx_auto_t s;
  double t, on = 0, first = 0;
  memset(&s, 0, sizeof s);
  for (t = 0; t < 7200; t += 0.05)
    if (fx_auto(&s, 1, fmod(t, 8) < 0.05, 0.05, rand)) { on += 0.05; if (!first) first = t; }
  assert(first >= 90 && on / 7200 > 0.08 && on / 7200 < 0.2);
  memset(&s, 0, sizeof s);
  for (t = 0; t < 400; t += 0.05) assert(!fx_auto(&s, 0, 1, 0.05, one));
  assert(fx_auto(&s, 1, 1, 0.05, one));            /* due: as soon as it may */
  fx_by_hand(&s);
  for (t = 0; t < 59; t += 0.05) assert(fx_auto(&s, 1, 1, 0.05, one));
  for (t = 0; t < 2; t += 0.05) fx_auto(&s, 1, 1, 0.05, one);
  assert(!s.on && !s.hand);
  puts("PASS auto");
}

static void test_folds(void) {
  int i, k = 0, lo = 99, hi = 0;
  for (i = 0; i < 6; i++) k = fx_next_folds(k);
  assert(k == 0 && fx_next_folds(0) == 3 && fx_next_folds(8) == 0);
  music(0.5);
  for (i = 0; i < 2000; i++) {
    a.density = (i % 11) / 10.0;
    k = fx_pick_folds(&a, rand);
    if (k < lo) lo = k;
    if (k > hi) hi = k;
  }
  assert(lo == 3 && hi == 8);
  puts("PASS folds");
}

int main(void) {
  test_mirrors_cover();
  test_fades();
  test_tunnel();
  test_turns_and_dark();
  test_auto();
  test_folds();
  return 0;
}

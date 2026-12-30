/* tests for liquid.c */
#include "../liquid.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NX 21
#define NY 13
#define FIELD (NX * NY * 2)
static liquid_t l;

static void start(void) { memset(&l, 0, sizeof(l)); srand(7); }

static void step(double secs, int showing, double tempo, double calm, double way) {
  int i, n = (int) (secs * 60 + 0.5);
  for (i = 0; i < n; i++) liquid_step(&l, showing, tempo, calm, way, 1 / 60.0, rand);
}

static void field(double *f) {
  int i, j;
  for (j = 0; j < NY; j++)
    for (i = 0; i < NX; i++, f += 2)
      liquid_at(&l, i * 16 - 160, j * 16 - 96, f, f + 1);
}

static double rms(const double *a, const double *b) {
  double s = 0;
  int i;
  for (i = 0; i < FIELD; i++) { double d = a[i] - (b ? b[i] : 0); s += d * d; }
  return sqrt(s / (FIELD / 2));
}

/* before any pick (bands, classic) it is the crossed waves it always was */
static void test_plain_waves(void) {
  double x, y, dx, dy;
  start();
  step(2, 0, 0, 0, 1);
  assert(fabs(l.clock - 2) < 0.01);
  for (y = -90; y <= 90; y += 30)
    for (x = -150; x <= 150; x += 30) {
      liquid_at(&l, x, y, &dx, &dy);
      assert(fabs(dx - sin(y * 0.045 + l.clock * 1.7)) < 1e-6);
      assert(fabs(dy - cos(x * 0.035 + l.clock * 1.3)) < 1e-6);
    }
  printf("PASS plain_waves\n");
}

static void test_each_spell_differs(void) {
  static double f[2][FIELD];
  int i, last = 0, seen[LIQ_N + 1] = { 0 };
  double lo = 9, hi = 0;
  start();
  for (i = 0; i < 200; i++) {
    liquid_new(&l, 0, 0.3, rand);
    liquid_step(&l, 1, 0.5, 0.3, 1, 1 / 60.0, rand);
    assert(l.shape >= 1 && l.shape <= LIQ_N && l.shape != last);
    seen[last = l.shape]++;
    if (l.is.size < lo) lo = l.is.size;
    if (l.is.size > hi) hi = l.is.size;
    field(f[i & 1]);
    if (i) assert(rms(f[0], f[1]) > 0.3);
  }
  for (i = 1; i <= LIQ_N; i++) assert(seen[i] > 30);
  assert(hi / lo > 2);
  printf("PASS each_spell_differs\n");
}

/* strong enough to see, never a tear, whatever the look */
static void test_smooth_and_even(void) {
  static double f[FIELD];
  int i, n;
  start();
  for (n = 0; n < 300; n++) {
    double r, x, y;
    liquid_new(&l, 0, (n % 5) / 4.0, rand);
    step(n % 7 + 0.1, 1, 0.5, 0.5, 1);
    field(f);
    r = rms(f, 0);
    assert(r > 0.4 && r < 1.5);
    for (i = 0; i < FIELD; i++) assert(fabs(f[i]) < 2.2);
    for (y = -100; y <= 100; y += 10)
      for (x = -160; x < 160; x += 2) {
        double a, b, c, d;
        liquid_at(&l, x, y, &a, &b);
        liquid_at(&l, x + 2, y, &c, &d);
        assert(fabs(a - c) < 0.35 && fabs(b - d) < 0.35);
      }
  }
  printf("PASS smooth_and_even\n");
}

/* a long spell turns into something else, and gets there without a jump */
static void test_long_spell_moves_on(void) {
  static double f[2][FIELD];
  int i, shape, changes = 0;
  start();
  liquid_new(&l, 0, 0, rand);
  shape = l.shape;
  step(0.1, 1, 0.5, 0, 1);
  field(f[0]);
  for (i = 1; i < 60 * 120; i++) {
    liquid_step(&l, 1, 0.5, 0, 1, 1 / 60.0, rand);
    field(f[i & 1]);
    assert(rms(f[0], f[1]) < 0.12);
    if (l.shape != shape) { changes++; shape = l.shape; }
  }
  assert(changes >= 2 && changes <= 6);
  /* not while another style shows */
  step(120, 0, 0.5, 0, 1);
  assert(l.shape == shape);
  printf("PASS long_spell_moves_on\n");
}

static void test_follows_tempo(void) {
  double slow, fast;
  start();
  step(10, 1, 0.05, 1, 1);     /* 66 bpm, calm */
  slow = l.clock;
  start();
  step(10, 1, 0.65, 0, 1);     /* 138 bpm, lively */
  fast = l.clock;
  assert(slow > 2 && fast > 2 * slow);
  printf("PASS follows_tempo\n");
}

/* a flip: the pools spin the other way, the ripples run back */
static void test_turned_round(void) {
  static double f[2][FIELD];
  double c;
  int i;
  start();
  do liquid_new(&l, 0, 0, rand); while (l.shape != 1 + LIQ_POOLS);
  l.is.w[LIQ_WAVES] = l.to.w[LIQ_WAVES] = 0;
  l.is.w[LIQ_RINGS] = l.to.w[LIQ_RINGS] = 0;
  step(0.1, 0, 0.5, 0, 1);
  field(f[0]);
  c = l.clock;
  step(0.5, 0, 0.5, 0, -1);
  assert(l.clock < c);
  field(f[1]);
  for (i = 0; i < FIELD; i++) f[1][i] = -f[1][i];
  assert(rms(f[0], f[1]) < 0.3 * rms(f[0], 0));
  printf("PASS turned_round\n");
}

int main(void) {
  test_plain_waves();
  test_each_spell_differs();
  test_smooth_and_even();
  test_long_spell_moves_on();
  test_follows_tempo();
  test_turned_round();
  return 0;
}

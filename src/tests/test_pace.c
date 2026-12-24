/* tests for pace.c */
#include "../pace.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define DT (1.0 / 60)

static unsigned seed = 12345;
static int rnd(void) {
  seed = seed * 1103515245u + 12345u;
  return (int)((seed >> 8) & 0x7fffff);
}

static pace_state_t S;

static void fresh(double t, int view) {
  memset(&S, 0, sizeof S);
  assert(pace_update(&S, t, view, 0, 0, rnd) == PACE_NONE);
}

/* runs frames from *t until a change is due, at most secs; how long it took,
   or -1 */
static double run(double *t, int view, double secs, int *why) {
  double t0 = *t;
  while (*t - t0 < secs) {
    *t += DT;
    if ((*why = pace_update(&S, *t, view, 0, 0, rnd))) return *t - t0;
  }
  return -1;
}

static void test_hold_range(void) {
  double t = 100;
  int i, why, bin[4] = { 0, 0, 0, 0 };
  fresh(t, 3);
  for (i = 0; i < 400; i++) {
    double d = run(&t, 3, 60, &why);
    assert(why == PACE_TIMED && S.last == PACE_TIMED);
    assert(d >= 20 - 1e-6 && d <= 40 + 2 * DT);
    bin[d < 25 ? 0 : d < 30 ? 1 : d < 35 ? 2 : 3]++;
    pace_restart(&S, t, 3, rnd);
  }
  for (i = 0; i < 4; i++) assert(bin[i] > 60);      /* 100 each, evenly spread */
  printf("PASS test_hold_range\n");
}

static void test_due_until_restart(void) {
  double t = 0;
  int why;
  fresh(t, 3);
  assert(run(&t, 3, 60, &why) > 0);
  assert(pace_update(&S, t + DT, 3, 0, 0, rnd) == PACE_TIMED);
  pace_restart(&S, t + DT, 5, rnd);
  assert(pace_update(&S, t + 2 * DT, 5, 0, 0, rnd) == PACE_NONE);
  assert(S.since == t + DT);        /* the new view was no outside change */
  printf("PASS test_due_until_restart\n");
}

static void test_jump(void) {
  fresh(0, 3);
  S.hold = 35;
  assert(pace_update(&S, 5, 3, 0, 1, rnd) == PACE_NONE);
  assert(pace_update(&S, 19.99, 3, 0, 1, rnd) == PACE_NONE);
  assert(pace_update(&S, 20.01, 3, 0, 0, rnd) == PACE_NONE);  /* not kept */
  assert(pace_update(&S, 25, 3, 0, 0, rnd) == PACE_NONE);
  assert(pace_update(&S, 26, 3, 0, 1, rnd) == PACE_JUMP);
  assert(S.last == PACE_JUMP);
  printf("PASS test_jump\n");
}

static void test_outside_change(void) {
  fresh(0, 3);
  S.hold = 20;
  /* the view changed on the very frame it was due: it gets its own time */
  assert(pace_update(&S, 20.5, 4, 0, 1, rnd) == PACE_NONE);
  assert(S.since == 20.5 && S.view == 4);
  assert(S.hold >= 20 && S.hold <= 40);
  assert(pace_update(&S, 40.4, 4, 0, 1, rnd) == PACE_NONE);
  assert(pace_update(&S, 60.6, 4, 0, 0, rnd) == PACE_TIMED);
  printf("PASS test_outside_change\n");
}

static void test_held(void) {
  double t;
  fresh(0, 3);
  for (t = 1; t < 200; t += 1)      /* other views come and go meanwhile */
    assert(pace_update(&S, t, (int) t % 5, 1, 1, rnd) == PACE_NONE);
  assert(pace_update(&S, 200, 3, 0, 1, rnd) == PACE_NONE);
  assert(S.since == 200 && S.view == 3);
  assert(pace_update(&S, 219.9, 3, 0, 1, rnd) == PACE_NONE);
  assert(pace_update(&S, 240.1, 3, 0, 0, rnd) == PACE_TIMED);
  printf("PASS test_held\n");
}

static void test_off(void) {
  fresh(0, 3);
  pace_off(&S);
  assert(pace_update(&S, 300, 3, 0, 1, rnd) == PACE_NONE);
  assert(S.since == 300);
  assert(pace_update(&S, 340.1, 3, 0, 0, rnd) == PACE_TIMED);
  printf("PASS test_off\n");
}

int main(void) {
  test_hold_range();
  test_due_until_restart();
  test_jump();
  test_outside_change();
  test_held();
  test_off();
  return 0;
}

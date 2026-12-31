/* tests for steady.c: a clock is simulated */
#include "../steady.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

#define PERIOD (1 / 80.0)

static double now = 100;

/* runs n frames; light ones take a, those that step b.  the gaps between
   pictures from frame `from` on: shortest, longest and mean */
static void run(int n, int from, double a, double b, double late,
                double *lo, double *hi, double *mean) {
  double due = 0, last = 0, sum = 0;
  int i;
  *lo = 1e9; *hi = 0;
  for (i = 0; i < n; i++) {
    int heavy = (due += 30 / 80.0) >= 1;
    double w;
    if (heavy) due -= 1;
    w = steady_wait(heavy, now, PERIOD);
    assert(w >= 0 && w <= PERIOD);
    if (w > 0) now += w + late;
    steady_woke(now);
    steady_kind(heavy);
    now += heavy ? b : a;
    steady_shown(now);
    if (i >= from) {
      double gap = now - last;
      if (gap < *lo) *lo = gap;
      if (gap > *hi) *hi = gap;
      sum += gap;
    }
    last = now;
    now += 0.0002;                       /* the events */
  }
  *mean = sum / (n - from);
}

static void test_even(void) {
  double lo, hi, mean;
  run(400, 60, 0.002, 0.008, 0.0005, &lo, &hi, &mean);
  assert(hi - lo < 0.0012);
  assert(fabs(mean - PERIOD) < 0.0001);
  puts("PASS even");
}

/* a view with much more to do: even again soon after */
static void test_change(void) {
  double lo, hi, mean;
  run(100, 60, 0.002, 0.003, 0, &lo, &hi, &mean);
  run(200, 60, 0.004, 0.010, 0, &lo, &hi, &mean);
  assert(hi - lo < 0.001);
  puts("PASS change");
}

/* more work than there is time for: never sleeps before a heavy frame, and
   takes no longer than the work needs */
static void test_too_much(void) {
  double lo, hi, mean;
  run(400, 60, 0.002, 0.020, 0, &lo, &hi, &mean);
  assert(hi < 0.0205 && lo > 0.011);
  puts("PASS too_much");
}

/* one long stall (the window goes fullscreen) is forgotten at once */
static void test_stall(void) {
  double lo, hi, mean;
  run(100, 60, 0.002, 0.008, 0, &lo, &hi, &mean);
  now += 1;
  run(60, 12, 0.002, 0.008, 0, &lo, &hi, &mean);
  assert(hi - lo < 0.001);
  puts("PASS stall");
}

/* a hit steps the view when it wasn't due: the time is won back, so the
   average holds */
static void test_surprises(void) {
  double start = 0;
  int i;
  for (i = 0; i < 1000; i++) {
    int heavy = i % 5 == 0, hit = i % 7 == 3;
    double w = steady_wait(heavy, now, PERIOD);
    if (i == 100) start = now;
    now += w;
    steady_woke(now);
    steady_kind(heavy || hit);
    now += heavy || hit ? 0.009 : 0.002;
    steady_shown(now);
  }
  assert((now - start) / 900 < PERIOD + 0.0001);
  puts("PASS surprises");
}

/* the display's own rate, or a whole part of it, near what was asked for */
static void test_rate(void) {
  assert(fabs(steady_rate(60, 80) - 60) < 0.1 && steady_rate(60, 80) < 60);
  assert(fabs(steady_rate(120, 80) - 60) < 0.1);
  assert(fabs(steady_rate(144, 80) - 72) < 0.1);
  assert(fabs(steady_rate(75, 80) - 75) < 0.1);
  assert(steady_rate(0, 80) == 80);
  puts("PASS rate");
}

/* sleeping always takes a little longer than asked: that is won back too */
static void test_oversleep(void) {
  double start = 0;
  int i;
  for (i = 0; i < 1000; i++) {
    double w = steady_wait(i % 2, now, PERIOD);
    if (i == 100) start = now;
    now += w + 0.0005;
    steady_woke(now);
    steady_kind(i % 2);
    now += i % 2 ? 0.004 : 0.002;
    steady_shown(now);
  }
  assert(fabs((now - start) / 900 - PERIOD) < 0.00005);
  puts("PASS oversleep");
}

int main(void) {
  test_rate();
  test_oversleep();
  test_even();
  test_change();
  test_too_much();
  test_stall();
  test_surprises();
  return 0;
}

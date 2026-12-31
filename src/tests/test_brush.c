/* blooms (brush.c): when, and where */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "brush.h"

static unsigned char ix[BRUSH_W * BRUSH_H_], so[BRUSH_W * BRUSH_H_];
static analysis_t a;
static double mx, my;
static int look(int fresh) {
  double n = 0; int i, any = brush_paint(ix, so, fresh);
  mx = my = 0;
  for (i = 0; i < BRUSH_W * BRUSH_H_; i++) {
    mx += so[i] * (i % BRUSH_W); my += so[i] * (i / BRUSH_W); n += so[i];
    if (so[i]) assert(ix[i] != 0);
  }
  if (n > 0) { mx /= n; my /= n; }
  return any && n > 0;
}
static int run(double secs, int on) {
  int n = 0;
  for (; secs > 0; secs -= 0.0125) { n += brush_step(&a, on, 0.0125); a.bass_accent = a.jump = 0; }
  return n;
}
static void test_only_standout_hits(void) {
  memset(&a, 0, sizeof a); brush_reset();
  a.beat = a.onset = a.bass_hit = 1;
  assert(run(5, 1) == 0 && !look(0));          /* an ordinary beat: nothing */
  a.bass_accent = 1; assert(run(0.1, 0) == 0); /* off */
  a.bass_accent = 1; assert(run(0.1, 1) == 1 && look(1) && look(0));
  a.bass_accent = 1; assert(run(1, 1) == 0);   /* too soon after it */
  assert(!look(0));                            /* and the first has dried */
  run(3.5, 1); a.jump = 1; assert(run(0.1, 1) == 1);
  puts("PASS only_standout_hits");
}
static void test_all_over_the_picture(void) {
  int i, part[4] = { 0, 0, 0, 0 }; double x = -999, y = 0;
  memset(&a, 0, sizeof a); brush_reset();
  for (i = 0; i < 80; i++) {
    a.bass_accent = 1; assert(run(0.05, 1) == 1); look(1);
    assert(hypot(mx - x, my - y) > 40);        /* never the same place twice running */
    x = mx; y = my;
    part[(mx > 160) + 2 * (my > 100)]++;
    run(4.5, 1);
  }
  printf("quarters: %d %d %d %d\n", part[0], part[1], part[2], part[3]);
  for (i = 0; i < 4; i++) assert(part[i] >= 8);
  puts("PASS all_over_the_picture");
}
int main(void) { test_only_standout_hits(); test_all_over_the_picture(); return 0; }

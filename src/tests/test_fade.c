/* tests for fade.c */
#include "../fade.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* what is left of a white pulse (255 down to 0) after secs */
static int left(int hz, double secs) {
  int v = 255, i, n = (int) (secs * hz + 0.5);
  for (i = 0; i < n; i++) v += fade_part(-v, fade_share(1.0 / hz));
  return v;
}

/* the same fade at any display's rate */
static void test_same_at_any_rate(void) {
  double t;
  for (t = 0.05; t < 0.4; t += 0.05) {
    int want = left(77, t);
    assert(abs(left(60, t) - want) <= 14);
    assert(abs(left(50, t) - want) <= 14);
    assert(abs(left(120, t) - want) <= 14);
  }
  assert(left(60, 0.1) < 100);
  puts("PASS same_at_any_rate");
}

/* it ends, both up and down, and never goes past */
static void test_ends(void) {
  int hz, up, down, i;
  for (hz = 30; hz <= 240; hz *= 2) {
    double share = fade_share(1.0 / hz);
    for (up = 0, down = 255, i = 0; i < hz; i++) {
      up += fade_part(255 - up, share);
      down += fade_part(-down, share);
      assert(up <= 255 && down >= 0);
    }
    assert(up == 255 && down == 0);
  }
  assert(fade_part(0, 0.5) == 0);
  puts("PASS ends");
}

/* a hitch or a clock that stands still doesn't make a jump */
static void test_odd_gaps(void) {
  assert(fade_share(0) == 0 && fade_share(-1) == 0);
  assert(fade_part(200, 0) == 0);
  assert(fade_share(30) < 0.75);
  puts("PASS odd_gaps");
}

int main(void) {
  test_ends();
  test_same_at_any_rate();
  test_odd_gaps();
  return 0;
}

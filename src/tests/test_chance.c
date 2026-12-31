/* tests for chance.c */
#include "../chance.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int a[8]; long b[8]; } draw_t;
static draw_t draw(unsigned seed) {
  draw_t d;
  int i;
  memset(&d, 0, sizeof d);
  chance_seed(seed);
  for (i = 0; i < 8; i++) d.a[i] = rand();
  for (i = 0; i < 8; i++) d.b[i] = random();
  return d;
}

/* another launch, a second later: other numbers from both */
static void test_launches_differ(void) {
  draw_t x = draw(1000), y = draw(1001);
  assert(memcmp(x.a, y.a, sizeof x.a));
  assert(memcmp(x.b, y.b, sizeof x.b));
  puts("PASS launches_differ");
}

/* -seed gives the same show again */
static void test_seed_repeats(void) {
  draw_t x = draw(7), y = draw(7);
  assert(!memcmp(&x, &y, sizeof x));
  puts("PASS seed_repeats");
}

int main(void) {
  test_seed_repeats();
  test_launches_differ();
  return 0;
}

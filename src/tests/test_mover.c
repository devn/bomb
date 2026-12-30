/* tests for mover.c */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../mover.h"

#define N (MOVER_W * MOVER_H_)
static unsigned char g[N], was[N];
static analysis_t a;

static double change(void) {
  double d = 0;
  int i;
  for (i = 0; i < N; i++) d += abs(g[i] - was[i]);
  return d / N;
}
static void step(int beat) {
  mover_listen(&a, beat);
  memcpy(was, g, N);
  mover_frame(1 / 30.0, g);
}

/* each has bright and dark enough to drive the image modes, moves all the
   time, never jumps, and answers a beat */
static void test_each(void) {
  int k, i, j;
  for (k = 0; k < MOVER_N; k++) {
    double usual = 0, beat, most = 0;
    memset(&a, 0, sizeof a);
    a.intensity = 0.6; a.bass_rel = 0.5;
    mover_show(k);
    for (i = 0; i < 60; i++) step(0);
    assert(mover_kind() == k);
    for (i = 0; i < 300; i++) {
      int bright = 0, dark = 0;
      step(0);
      usual += change() / 300;
      if (change() > most) most = change();
      for (j = 0; j < N; j++) bright += g[j] > 180, dark += g[j] < 75;
      assert(bright > N / 12 && dark > N / 12);
    }
    step(1);
    beat = change();
    for (i = 0; i < 3; i++) { step(0); if (change() > beat) beat = change(); }
    printf("%-8s usual %.1f most %.1f beat %.1f\n", mover_name[k], usual, most, beat);
    assert(usual > 0.5 && most < 3 * usual + 4 && beat > 1.3 * usual);
  }
  puts("PASS each");
}

/* one fades into the next, and a new section brings another */
static void test_changes(void) {
  int i, k;
  mover_show(0);
  for (i = 0; i < 60; i++) step(0);
  mover_show(3);
  for (i = 0; i < 40; i++) { step(0); assert(change() < 40); }
  for (i = 0; i < 500; i++) step(0);
  k = mover_kind();
  a.section = 1; step(0); a.section = 0;
  assert(mover_kind() != k);
  k = mover_kind();
  for (i = 0; i < 30; i++) step(0);
  a.section = 1; step(0); a.section = 0;      /* too soon */
  assert(mover_kind() == k);
  puts("PASS changes");
}

/* a section heard while it was off doesn't change the one it starts with */
static void test_start(void) {
  int i;
  for (i = 0; i < 600; i++) step(0);
  a.section = 1; mover_listen(&a, 1); a.section = 0;
  mover_start(2);
  step(0);
  assert(mover_kind() == 2);
  puts("PASS start");
}

/* in silence it only drifts */
static void test_silence(void) {
  int i;
  double loud = 0, still = 0;
  mover_show(0);
  a.intensity = 0.8;
  for (i = 0; i < 90; i++) { step(0); loud += change(); }
  a.intensity = 0; a.bass_rel = 0;
  for (i = 0; i < 150; i++) step(0);
  for (i = 0; i < 90; i++) { step(0); still += change(); }
  assert(still > 0 && still < loud / 3);
  puts("PASS silence");
}

/* auto mode brings one now and then, at a moment, and never when it may not */
static void test_auto(void) {
  mover_auto_t s;
  int i, was = 0, starts = 0, on = 0, off_moment = 0;
  memset(&s, 0, sizeof s);
  srand(5);
  for (i = 0; i < 30 * 3600; i++) {
    int now = mover_auto(&s, 1, i % 15 == 0, 1 / 30.0, rand);
    if (now && !was) { starts++; off_moment += i % 15 != 0; }
    on += now;
    was = now;
  }
  assert(starts > 8 && starts < 18 && !off_moment);        /* in an hour */
  assert(on < 30 * 3600 / 10);                 /* the plain views have the rest */
  memset(&s, 0, sizeof s);
  for (i = 0; i < 30 * 600; i++) assert(!mover_auto(&s, 0, 1, 1 / 30.0, rand));
  assert(mover_auto(&s, 1, 1, 1 / 30.0, rand));            /* it was due */
  memset(&s, 0, sizeof s);
  for (i = 0; i < 30 * 370 && !s.on; i++) mover_auto(&s, 1, 0, 1 / 30.0, rand);
  assert(s.on);                                            /* no beats at all */
  /* one started by hand has a minute, then a full wait follows */
  mover_by_hand(&s);
  for (i = 0; mover_auto(&s, 0, 1, 1 / 30.0, rand); i++) assert(i < 30 * 61);
  assert(i > 30 * 59);
  for (i = 0; i < 30 * 170; i++) assert(!mover_auto(&s, 1, 1, 1 / 30.0, rand));
  puts("PASS auto");
}

int main(void) {
  test_each();
  test_changes();
  test_start();
  test_silence();
  test_auto();
  return 0;
}

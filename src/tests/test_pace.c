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

static void test_clock_back(void) {
  fresh(1000, 3);
  assert(pace_update(&S, 500, 3, 0, 0, rnd) == PACE_NONE);
  assert(S.since == 500);
  assert(pace_update(&S, 540.1, 3, 0, 0, rnd) == PACE_TIMED);
  /* a wait can't be longer than the clock says either */
  fresh(1000, 3);
  assert(!pace_ask(&S, 1000, 3, PACE_WORD));
  pace_ask(&S, 500, 3, PACE_WORD);
  assert(S.wait[PACE_WORD] == 500);
  printf("PASS test_clock_back\n");
}

static void test_show_waits(void) {
  fresh(0, 3);
  S.hold = 35;
  assert(!pace_ask(&S, 5, 3, PACE_WORD));
  assert(!pace_ask(&S, 19.9, 3, PACE_WORD));
  assert(pace_ask(&S, 20.1, 3, PACE_WORD));
  assert(pace_ask(&S, 20.1, 3, PACE_CAMERA));
  assert(!pace_ask(&S, 20.1, 4, PACE_WORD));    /* the view just changed */
  assert(S.waiting[PACE_WORD] && S.wait[PACE_WORD] == 5);
  pace_shown(&S, PACE_WORD);
  assert(!S.waiting[PACE_WORD] && S.waiting[PACE_CAMERA]);
  /* something else has the view, and then a new one gets its time */
  pace_update(&S, 30, 3, 1, 0, rnd);
  assert(!pace_ask(&S, 31, 3, PACE_WORD));
  pace_update(&S, 32, 3, 0, 0, rnd);
  assert(!pace_ask(&S, 51, 3, PACE_WORD));
  assert(pace_ask(&S, 52.1, 3, PACE_WORD));
  assert(S.wait[PACE_WORD] == 31);              /* it kept its place */
  printf("PASS test_show_waits\n");
}

static void test_overdue_goes_first(void) {
  int what;
  for (what = 0; what < PACE_SHOWS; what++) {
    fresh(0, 3);
    S.hold = 25;
    pace_ask(&S, 1, 3, what);
    pace_ask(&S, 25.1, 3, what);
    assert(pace_update(&S, 25.1, 3, 0, 0, rnd) == PACE_TIMED); /* not yet 60 */
    pace_restart(&S, 40, 3, rnd);
    S.hold = 22;
    pace_ask(&S, 62.1, 3, what);
    assert(pace_update(&S, 62.1, 3, 0, 1, rnd) == PACE_NONE);  /* 61 s */
    /* it stopped asking (turned off, say): it holds nothing up */
    assert(pace_update(&S, 62.2, 3, 0, 0, rnd) == PACE_TIMED);
    pace_ask(&S, 62.3, 3, what);
    pace_shown(&S, what);
    assert(pace_update(&S, 62.3, 3, 0, 0, rnd) == PACE_TIMED);
  }
  printf("PASS test_overdue_goes_first\n");
}

/* a word that asks for a turn and waits up to 5 s for a beat always gets
   one, while the pace and jumps change the view all the time */
static void test_no_starving(void) {
  double t = 0, asked = -1, ready = -1, worst = 0;
  int shown = 0, why;
  fresh(t, 3);
  while (t < 20000) {
    t += DT;
    if (asked < 0 && rnd() % 2000 == 0) { asked = t; ready = -1; }
    if (asked >= 0) {
      if (!pace_ask(&S, t, 3, PACE_WORD)) ready = -1;
      else if (ready < 0) ready = t;
      if (ready >= 0 && t >= ready + 5) {       /* no beat ever comes */
        pace_shown(&S, PACE_WORD);
        assert(t - S.since >= 20);
        if (t - asked > worst) worst = t - asked;
        asked = -1;
        shown++;
        pace_restart(&S, t, 3, rnd);
      }
    }
    if ((why = pace_update(&S, t, 3, 0, rnd() % 200 == 0, rnd)))
      pace_restart(&S, t, 3, rnd);
  }
  assert(shown > 100 && worst < 60 + 40 + 5 + 1);
  printf("PASS test_no_starving\n");
}

/* every view comes up, favorites about twice as often, and none again soon */
static void test_pick_view(void) {
  pace_recent_t r;
  int count[22] = { 0 }, last[22], fav = 1 << 2 | 1 << 7, i, v, now = 0;
  memset(&r, 0, sizeof r);
  for (v = 0; v < 22; v++) last[v] = -99;
  for (i = 0; i < 22000; i++) {
    v = pace_pick_view(&r, now, 22, -1, fav, rnd);
    assert(v >= 0 && v < 22 && i - last[v] > PACE_RECENT);
    last[v] = i;
    count[v]++;
    now = v;
  }
  for (v = 0; v < 22; v++) {
    if (fav >> v & 1) assert(count[v] > 1300 && count[v] < 2100);
    else assert(count[v] > 750 && count[v] < 1150);
  }
  /* few allowed: still only those, and another one if there is one */
  for (i = 0, now = 3; i < 100; i++) {
    v = pace_pick_view(&r, now, 22, 1 << 3 | 1 << 21, fav, rnd);
    assert((v == 3 || v == 21) && v != now);
    now = v;
  }
  assert(pace_pick_view(&r, 4, 22, 1 << 4, fav, rnd) == 4);
  assert(pace_pick_view(0, 4, 22, 0, fav, rnd) == 4);
  printf("PASS test_pick_view\n");
}

int main(void) {
  test_hold_range();
  test_due_until_restart();
  test_jump();
  test_outside_change();
  test_held();
  test_off();
  test_clock_back();
  test_show_waits();
  test_overdue_goes_first();
  test_no_starving();
  test_pick_view();
  return 0;
}

/* tests for cut.c */
#include "../cut.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define DT (1.0 / 60)
#define EPS_GAP (1.0 / 3.0 - 1e-4)

static unsigned seed = 12345;
static int rnd(void) {
  seed = seed * 1103515245u + 12345u;
  return (int)((seed >> 8) & 0x7fffff);
}

static cut_state_t S;

static void fresh(int kind) {
  cut_reset(&S, rnd);
  S.kind = kind;
}

/* start a rotation by hand with a given cue */
static void start(int kind, int cue, double t) {
  fresh(kind);
  S.active = 1;
  S.cue = cue;
  S.last_cut = t;
  S.last_slot = 0;
  S.last_beat_t = t;
  S.since = t;
  S.low_since = -1;
  S.burst = 1000;       /* cue and leave tests: no burst cap */
}

/* a beat falls on frame f when it crosses a multiple of the period */
static int beat_at(double t, double period) {
  return (int)((t + 1e-9) / period) != (int)((t - DT + 1e-9) / period);
}

static void test_enter_after_4_beats(void) {
  double t;
  int beats = 0, enter_beat = 0;
  fresh(CUT_LIFT);
  for (t = DT; t < 10; t += DT) {
    int b = beat_at(t, 0.5);
    int r = cut_update(&S, t, 0.8, 0.0, b, 0, rnd);
    if (b) beats++;
    if (r == CUT_ENTER) { enter_beat = beats; break; }
  }
  assert(enter_beat == 4);
  assert(S.active && S.last_slot == 0);
  printf("PASS test_enter_after_4_beats\n");
}

static void test_enter_without_beats(void) {
  double t, got = -1;
  fresh(CUT_STRETCH);
  for (t = 0; t < 10; t += DT)
    if (cut_update(&S, t, 0.0, 0.8, 0, 0, rnd) == CUT_ENTER) { got = t; break; }
  assert(got > 2.0 - 1.5 * DT && got < 2.0 + 1.5 * DT);
  printf("PASS test_enter_without_beats\n");
}

static void test_no_flicker(void) {
  double t;
  int n = 0, k = 0;
  fresh(CUT_LIFT);
  for (t = DT; t < 30; t += DT) {
    int b = beat_at(t, 0.5);
    double m;
    if (b) k++;
    m = (k & 1) ? 0.65 : 0.75;
    if (cut_update(&S, t, m, m, b, 0, rnd) == CUT_ENTER) n++;
  }
  assert(n == 0);
  printf("PASS test_no_flicker\n");
}

static void test_leave_after_4_low_beats(void) {
  double t;
  int beats = 0, left = 0;
  start(CUT_STRETCH, CUE_BEAT, 0);
  for (t = DT; t < 10; t += DT) {
    int b = beat_at(t, 0.5);
    int r = cut_update(&S, t, 0.9, 0.45, b, 0, rnd);
    if (b) beats++;
    if (r == CUT_LEAVE) { left = beats; break; }
  }
  assert(left == 4);
  assert(!S.active);
  /* in the gap between the thresholds it stays */
  start(CUT_STRETCH, CUE_BEAT, 0);
  for (t = DT; t < 30; t += DT)
    assert(cut_update(&S, t, 0.9, 0.55, beat_at(t, 0.5), 0, rnd) != CUT_LEAVE);
  assert(S.active);
  printf("PASS test_leave_after_4_low_beats\n");
}

static void test_leave_on_silence(void) {
  start(CUT_STRETCH, CUE_BEAT, 0);
  assert(cut_update(&S, 1.0, 0.9, 0.9, 0, 0, rnd) == CUT_NONE);
  assert(cut_update(&S, 1.1, 0.9, 0.9, 0, 1, rnd) == CUT_LEAVE);
  assert(!S.active);
  assert(cut_update(&S, 1.2, 0.0, 0.0, 0, 1, rnd) == CUT_NONE);   /* once */
  printf("PASS test_leave_on_silence\n");
}

/* every rotation, of either kind, is a burst of 8-16 beats even while
   the music stays intense */
static void test_burst(void) {
  int kind, run, lo = 99, hi = 0;
  for (kind = CUT_LIFT; kind <= CUT_STRETCH; kind++)
    for (run = 0; run < 20; run++) {
      double t, t0 = -1;
      int beats = 0, left = -1;
      fresh(kind);
      for (t = DT; t < 60; t += DT) {
        int b = beat_at(t, 0.5);
        int r = cut_update(&S, t, 0.9, 0.9, b, 0, rnd);
        if (t0 >= 0 && b) beats++;
        if (r == CUT_ENTER) t0 = t;
        if (r == CUT_LEAVE) { left = beats; break; }
      }
      assert(t0 >= 0 && left >= 8 && left <= 16);
      if (left < lo) lo = left;
      if (left > hi) hi = left;
    }
  assert(hi > lo);                      /* the length varies */
  printf("PASS test_burst (%d-%d beats)\n", lo, hi);
}

/* without beats, a burst ends by the clock: 8-16 s */
static void test_burst_no_beats(void) {
  double t, t0 = -1, left = -1;
  fresh(CUT_STRETCH);
  for (t = DT; t < 60; t += DT) {
    int r = cut_update(&S, t, 0.9, 0.9, 0, 0, rnd);
    if (r == CUT_ENTER) t0 = t;
    if (r == CUT_LEAVE) { left = t - t0; break; }
  }
  assert(t0 >= 0 && left >= 8 - DT && left <= 16 + DT);
  printf("PASS test_burst_no_beats\n");
}

/* after a rotation: no new one for 30 s however intense, then one may */
static void test_cooldown(void) {
  double t, left = -1, again = -1;
  fresh(CUT_STRETCH);
  for (t = DT; t < 120; t += DT) {
    int b = beat_at(t, 0.5);
    int r = cut_update(&S, t, 0.9, 0.9, b, 0, rnd);
    if (r == CUT_LEAVE && left < 0) left = t;
    else if (r == CUT_ENTER && left >= 0) { again = t; break; }
  }
  assert(left > 0 && again >= left + 30 && again < left + 30 + 4);
  printf("PASS test_cooldown\n");
}

static void test_rate_cap(void) {
  double t, last = -10;
  int n = 0;
  start(CUT_STRETCH, CUE_BEAT, 0);
  for (t = DT; t < 10; t += DT) {
    int b = beat_at(t, 0.1);
    if (cut_due(&S, t, b, 0, -1)) {
      assert(t - last >= EPS_GAP);
      last = t;
      n++;
    }
  }
  assert(n > 0 && n <= 30);
  printf("PASS test_rate_cap\n");
}

static void test_fast_tempo_rotates(void) {
  double t;
  int visits[3] = {0, 0, 0}, i;
  start(CUT_STRETCH, CUE_BEAT, 0);
  for (t = DT; t < 20; t += DT) {
    int b = beat_at(t, 60.0 / 180);
    if (cut_due(&S, t, b, 0, -1)) {
      int was = S.last_slot;
      int p = cut_pick(&S, 3, -1, rnd);
      assert(p != was && p >= 0 && p < 3);
      visits[p]++;
    }
  }
  for (i = 0; i < 3; i++) assert(visits[i] >= 15);
  printf("PASS test_fast_tempo_rotates\n");
}

static void test_note_strength(void) {
  double t, last_loud = -1;
  int cuts = 0, i = 0;
  start(CUT_STRETCH, CUE_NOTE, 0);
  for (t = 0.05; t < 10; t += 0.05, i++) {
    int loud = (i % 20) == 19;
    if (cut_due(&S, t, 0, loud ? 0.9 : 0.3, -1)) {
      assert(loud);
      cuts++;
      last_loud = t;
    }
  }
  assert(cuts >= 8 && last_loud > 8.5);
  printf("PASS test_note_strength\n");
}

/* aubio's compressed velocities: a steady stream of 0.85 +- 0.02 with an
   accent at 0.95 every 2 s cuts on the accents only */
static void test_note_compressed(void) {
  double t;
  int cuts = 0, accents = 0, i = 0;
  start(CUT_STRETCH, CUE_NOTE, 0);
  for (t = 0.1; t < 20; t += 0.1, i++) {
    int accent = (i % 20) == 19;
    double v = accent ? 0.95 : 0.85 + 0.02 * ((rnd() % 2001) / 1000.0 - 1);
    accents += accent;
    if (cut_due(&S, t, 0, v, -1)) {
      assert(accent);
      cuts++;
    }
  }
  assert(cuts >= accents - 1);
  printf("PASS test_note_compressed\n");
}

/* no note stands out: the beat keeps the cuts coming, every 5th beat */
static void test_note_fallback(void) {
  double t;
  int cuts = 0, beats = 0, since = 0;
  start(CUT_STRETCH, CUE_NOTE, 0);
  for (t = DT; t < 20; t += DT) {
    int beat = beat_at(t, 0.5);
    beats += beat;
    since += beat;
    if (cut_due(&S, t, beat, 0.4, -1)) {
      assert(beat && since == 5);
      since = 0;
      cuts++;
    }
  }
  assert(cuts >= beats / 5 - 1);
  printf("PASS test_note_fallback\n");
}

static void test_beat2(void) {
  double t;
  int beats = 0, cuts = 0;
  start(CUT_STRETCH, CUE_BEAT2, 0);
  for (t = DT; t < 10; t += DT) {
    int b = beat_at(t, 0.5);
    int d = cut_due(&S, t, b, 0, -1);
    if (b) {
      beats++;
      assert(d == ((beats & 1) == 0));
    } else {
      assert(!d);
    }
    cuts += d;
  }
  assert(cuts == beats / 2);
  printf("PASS test_beat2\n");
}

static void test_pick_two(void) {
  int i;
  start(CUT_STRETCH, CUE_BEAT, 0);
  S.last_slot = 1;
  for (i = 0; i < 6; i++) assert(cut_pick(&S, 2, -1, rnd) == i % 2);
  printf("PASS test_pick_two\n");
}

static void test_phrase_pick(void) {
  start(CUT_STRETCH, CUE_PHRASE, 0);
  assert(cut_pick(&S, 3, 2, rnd) == 2);
  assert(cut_pick(&S, 3, 2, rnd) != 2);   /* never the same twice */
  printf("PASS test_phrase_pick\n");
}

static void test_no_phrase_cue_until_ready(void) {
  int i;
  for (i = 0; i < 200; i++) {
    double t;
    fresh(CUT_STRETCH);
    for (t = 0; t < 3; t += DT)
      if (cut_update(&S, t, 0, 0.9, 0, 0, rnd) == CUT_ENTER) break;
    assert(S.active && S.cue != CUE_PHRASE);
  }
  printf("PASS test_no_phrase_cue_until_ready\n");
}

int main(void) {
  test_enter_after_4_beats();
  test_enter_without_beats();
  test_no_flicker();
  test_leave_after_4_low_beats();
  test_leave_on_silence();
  test_burst();
  test_burst_no_beats();
  test_cooldown();
  test_rate_cap();
  test_fast_tempo_rotates();
  test_note_strength();
  test_note_compressed();
  test_note_fallback();
  test_beat2();
  test_pick_two();
  test_phrase_pick();
  test_no_phrase_cue_until_ready();
  return 0;
}

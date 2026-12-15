/* tests for cut.c */
#include "../cut.h"
#include <assert.h>
#include <math.h>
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
  cut_forget(&S);
  S.kind = kind;
}

/* start a rotation by hand with a given cue, keeping the song so far */
static void activate(int cue, double t) {
  S.active = 1;
  S.cue = cue;
  S.last_cut = t;
  S.last_slot = 0;
  S.last_beat_t = t;
  S.since = t;
  S.low_since = -1;
  S.refresh_in = 1000;  /* cue and leave tests: no refresh */
  S.refresh_t = t;
}

static void start(int kind, int cue, double t) {
  fresh(kind);
  activate(cue, t);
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

static void test_rate_cap(void) {
  double t, last = -10;
  int n = 0;
  start(CUT_STRETCH, CUE_BEAT, 0);
  for (t = DT; t < 10; t += DT) {
    int b = beat_at(t, 0.1);
    if (cut_due(&S, t, b, 0, -1, 1e9)) {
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
    if (cut_due(&S, t, b, 0, -1, 1e9)) {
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
    if (cut_due(&S, t, 0, loud ? 0.9 : 0.3, -1, 1e9)) {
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
    if (cut_due(&S, t, 0, v, -1, 1e9)) {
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
    if (cut_due(&S, t, beat, 0.4, -1, 1e9)) {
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
    int d = cut_due(&S, t, b, 0, -1, 1e9);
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

/* a quiet song: the measure wanders 0.3-0.5 with an 8 s peak at 0.62
   every 30 s.  The bar comes from the song's own peaks (its top 15%),
   so it cuts at the peaks, which a fixed 0.7 never would */
static double quiet(double t) {
  return fmod(t, 30) >= 20 && fmod(t, 30) < 28 ? 0.62 : 0.4 + 0.1 * sin(t * 0.7);
}

static void test_adaptive_bar_quiet_song(void) {
  double t;
  int enters = 0, bad = 0;
  fresh(CUT_STRETCH);
  for (t = DT; t < 180; t += DT) {
    double m = quiet(t);
    int b = beat_at(t, 0.6);
    cut_feed(&S, t, m, m, 100, 0.45);
    if (cut_update(&S, t, m, m, b, 0, rnd) == CUT_ENTER) {
      enters++;
      if (m < 0.6) bad++;
    }
  }
  assert(fabs(cut_enter_bar(&S) - 0.62) < 1e-6);
  assert(fabs(cut_leave_bar(&S) - 0.47) < 1e-6);
  assert(enters >= 2 && bad == 0);
  printf("PASS test_adaptive_bar_quiet_song (%d starts)\n", enters);
}

/* a flat 0.45: the bar never goes below 0.5, so it never starts; for
   the first 20 s the bars are the fixed 0.7 / 0.5 */
static void test_adaptive_bar_floor(void) {
  double t;
  int enters = 0;
  fresh(CUT_LIFT);
  for (t = DT; t < 180; t += DT) {
    int b = beat_at(t, 0.5);
    cut_feed(&S, t, 0.45, 0.45, 120, 0.5);
    if (t > 10 && t < 10 + DT) {
      assert(cut_enter_bar(&S) == 0.7 && cut_leave_bar(&S) == 0.5);
    }
    if (cut_update(&S, t, 0.45, 0.45, b, 0, rnd) == CUT_ENTER) enters++;
  }
  assert(fabs(cut_enter_bar(&S) - (0.5 + 0.2 * cut_calm(&S))) < 1e-9);
  assert(cut_leave_bar(&S) == 0.4);
  assert(enters == 0);
  printf("PASS test_adaptive_bar_floor\n");
}

/* the floor rises with calm: 0.5 energetic .. 0.7 calm, so a relaxed
   song's modest peaks never start a rotation */
static void test_bar_floor_calm(void) {
  double t;
  fresh(CUT_STRETCH);
  for (t = DT; t < 60; t += DT) cut_feed(&S, t, 0.55, 0.55, 70, 0.2);
  assert(cut_calm(&S) > 0.99);
  assert(fabs(cut_enter_bar(&S) - 0.7) < 1e-9);
  fresh(CUT_STRETCH);
  for (t = DT; t < 60; t += DT) cut_feed(&S, t, 0.55, 0.55, 128, 0.7);
  assert(cut_calm(&S) < 0.01);
  assert(fabs(cut_enter_bar(&S) - 0.55) < 1e-9);
  fresh(CUT_STRETCH);        /* a double-timed slow song reads as calm */
  for (t = DT; t < 60; t += DT) cut_feed(&S, t, 0.55, 0.55, 135, 0.2);
  assert(fabs(cut_enter_bar(&S) - 0.7) < 1e-9);
  printf("PASS test_bar_floor_calm\n");
}

/* a loud song: its own peaks never raise the bar above the fixed 0.7,
   so a loud stretch doesn't keep the next two minutes from cutting */
static void test_adaptive_bar_cap(void) {
  double t;
  fresh(CUT_STRETCH);
  for (t = DT; t < 180; t += DT) cut_feed(&S, t, 0.95, 0.95, 128, 0.7);
  assert(cut_enter_bar(&S) == 0.7);
  assert(fabs(cut_leave_bar(&S) - 0.55) < 1e-9);
  printf("PASS test_adaptive_bar_cap\n");
}

/* calm from tempo and density: slow and sparse 1, fast and busy 0,
   unknown 0.5 */
static void test_calm_value(void) {
  static const double in[][3] = {           /* bpm, density, calm */
    {70, 0.2, 1}, {128, 0.7, 0}, {100, 0.45, 0.5}, {0, -1, 0.5},
    {70, 0.7, 0.5}, {0, 0.2, 0.75}, {110, 0.3, 0.625},
    /* aubio double-times slow sparse songs: above 110 bpm with density
       under 0.45 the tempo counts as half */
    {120, 0.3, 1}, {135, 0.2, 1}, {135, 0.5, 1.0 / 6}, {135, 0.44, 0.7666667},
  };
  int i;
  double t;
  for (i = 0; i < (int) (sizeof in / sizeof in[0]); i++) {
    fresh(CUT_LIFT);
    assert(cut_calm(&S) == 0);              /* nothing heard yet */
    for (t = DT; t < 30; t += DT) cut_feed(&S, t, 0.5, 0.5, in[i][0], in[i][1]);
    assert(fabs(cut_calm(&S) - in[i][2]) < 1e-6);
  }
  printf("PASS test_calm_value\n");
}

/* while the measure stays high the rotation goes on, refreshing every
   16-32 beats with another cue */
static void test_refresh_cadence(void) {
  double t;
  int beats = 0, last = -1, n = 0, lo = 99, hi = 0, cue = -1, r;
  double in = 0;
  fresh(CUT_STRETCH);
  for (t = DT; t < 400; t += DT) {
    int b = beat_at(t, 0.5);
    r = cut_update(&S, t, 0.9, 0.9, b, 0, rnd);
    if (b && last >= 0) beats++;
    if (r == CUT_LEAVE) {      /* only the 20-40 s limit ends it */
      assert(t - in >= 20 - 0.1);
      last = -1;
    }
    if (r == CUT_ENTER) { last = 0; beats = 0; cue = S.cue; in = t; }
    if (r == CUT_REFRESH) {
      assert(beats >= 16 && beats <= 32);
      assert(S.cue != cue);
      cue = S.cue;
      if (beats < lo) lo = beats;
      if (beats > hi) hi = beats;
      beats = 0;
      n++;
    }
  }
  assert(n >= 12 && hi > lo);
  printf("PASS test_refresh_cadence (%d refreshes, %d-%d beats)\n", n, lo, hi);
}

/* about half the refreshes hold the view on screen 4-8 beats: no cuts */
static void test_refresh_hold(void) {
  double t;
  int refreshes = 0, holds = 0, held = -1, cuts = 0, lo = 99, hi = 0, r;
  fresh(CUT_LIFT);
  for (t = DT; t < 1800; t += DT) {
    int b = beat_at(t, 0.5);
    r = cut_update(&S, t, 0.9, 0.9, b, 0, rnd);
    if (r == CUT_REFRESH) {
      refreshes++;
      if (cut_holding(&S)) { holds++; held = 0; }
    }
    if (r == CUT_LEAVE) held = -1;         /* the rotation ran out */
    if (held >= 0 && b && r != CUT_REFRESH) held++;
    if (held >= 0 && !cut_holding(&S)) {
      assert(held >= 4 && held <= 8);
      if (held < lo) lo = held;
      if (held > hi) hi = held;
      held = -1;
    }
    if (cut_due(&S, t, b, b ? 0.99 : 0, -1, 1e9)) {
      assert(!cut_holding(&S));
      cuts++;
    }
  }
  assert(refreshes >= 30 && holds >= refreshes / 4 && holds <= refreshes * 3 / 4);
  assert(cuts > 100 && hi > lo);
  printf("PASS test_refresh_hold (%d of %d refreshes held, %d-%d beats)\n",
         holds, refreshes, lo, hi);
}

/* after LEAVE only a rest: 20 s + 60 s * calm, then it may start again */
static double rest_gap(double bpm, double density) {
  double t, left = -1;
  int entered = 0;
  fresh(CUT_STRETCH);
  for (t = DT; t < 400; t += DT) {
    int b = beat_at(t, 60 / bpm), r;
    /* high all along; from 130 s, silence ends the rotation it is in */
    cut_feed(&S, t, 0.9, 0.9, bpm, density);
    r = cut_update(&S, t, 0.9, 0.9, b, t >= 130 && left < 0 && S.active, rnd);
    if (r == CUT_ENTER) entered = 1;
    if (r == CUT_LEAVE && t >= 130 && left < 0) left = t;
    else if (r == CUT_ENTER && left >= 0) return t - left;
  }
  assert(entered);
  return -1;
}

static void test_rest_after_leave(void) {
  double g = rest_gap(128, 0.7);
  assert(g >= 20 && g < 20 + 3);
  g = rest_gap(70, 0.2);
  assert(g >= 80 && g < 80 + 5);
  printf("PASS test_rest_after_leave\n");
}

/* calm music: cuts at least 1/3 + 1 s apart, and never every beat */
static void test_calm_gap(void) {
  double t, last = -10;
  int n = 0, i, cues[4] = {0, 0, 0, 0};
  cut_song_t song;
  fresh(CUT_STRETCH);
  for (t = DT; t < 130; t += DT) cut_feed(&S, t, 0.9, 0.9, 70, 0.2);
  assert(cut_calm(&S) > 0.99);
  song = S.song;
  activate(CUE_BEAT, t);
  for (t += DT; t < 150; t += DT) {
    if (cut_due(&S, t, beat_at(t, 0.25), 0, -1, 1e9)) {
      assert(t - last >= 1.0 / 3 + 1.0 - 1e-4);
      last = t;
      n++;
    }
  }
  assert(n >= 12);
  for (i = 0; i < 200; i++) {
    fresh(CUT_STRETCH);
    S.song = song;
    for (t = 0; t < 3; t += DT)
      if (cut_update(&S, t, 0.95, 0.95, 0, 0, rnd) == CUT_ENTER) break;
    assert(S.active);
    cues[S.cue]++;
  }
  assert(cues[CUE_BEAT] == 0 && cues[CUE_BEAT2] > 0 && cues[CUE_NOTE] > 0);
  /* busy music no longer gets every-beat cuts either */
  for (i = 0; i < 200; i++) {
    fresh(CUT_STRETCH);
    for (t = 0; t < 3; t += DT)
      if (cut_update(&S, t, 0.95, 0.95, 0, 0, rnd) == CUT_ENTER) break;
    cues[S.cue]++;
  }
  assert(cues[CUE_BEAT] == 0 && cues[CUE_BEAT2] > 0);   /* never every beat */
  printf("PASS test_calm_gap (%d cuts in 20 s)\n", n);
}

/* no melt running, and the screen clear of one for 1.5 s + 2.5 s * calm,
   before a cut is due */
static void test_melt_settle(void) {
  double t, calms[2] = {0, 1};
  int i, j, n;
  for (i = 0; i < 2; i++) {
    double need = 1.5 + 2.5 * calms[i], first = -1;
    fresh(CUT_STRETCH);
    for (t = DT; t < 60; t += DT)
      cut_feed(&S, t, 0.9, 0.9, i ? 70 : 128, i ? 0.2 : 0.7);
    assert(fabs(cut_calm(&S) - calms[i]) < 1e-6);
    for (j = 0; j < 2; j++) {        /* clear 0 (melting) .. just short */
      activate(CUE_BEAT2, t);
      S.last_cut = t - 100;
      for (n = 0; n < 400; n++) {
        double clear = j ? need - 0.01 : 0;
        assert(!cut_due(&S, t + n * 0.25, 1, 0, -1, clear));
      }
    }
    activate(CUE_BEAT2, t);
    S.last_cut = t - 100;
    for (n = 0; n < 40 && first < 0; n++)     /* clear at last */
      if (cut_due(&S, t + n * 0.25, 1, 0, -1, need + 0.01)) first = n;
    assert(first >= 0 && first <= 1);
  }
  printf("PASS test_melt_settle\n");
}

/* a rotation ends 20-40 s after it began even if the music stays
   intense, and the rest follows */
static void test_rotation_max(void) {
  double t, in = -1, lo = 1e9, hi = 0;
  int leaves = 0, r;
  fresh(CUT_STRETCH);
  for (t = DT; t < 900; t += DT) {
    cut_feed(&S, t, 0.95, 0.95, 128, 0.7);
    r = cut_update(&S, t, 0.95, 0.95, beat_at(t, 0.5), 0, rnd);
    if (r == CUT_ENTER) in = t;
    if (r == CUT_LEAVE) {
      assert(in >= 0 && !S.active);
      if (t - in < lo) lo = t - in;
      if (t - in > hi) hi = t - in;
      leaves++;
    }
    if (r == CUT_REFRESH) assert(S.active);   /* refreshes still work */
  }
  assert(leaves >= 10 && lo >= 20 - 0.1 && hi <= 40 + 0.1 && hi > lo + 3);
  printf("PASS test_rotation_max (%d rotations, %.1f-%.1f s)\n", leaves, lo, hi);
}

/* every ^F status fits its line: all cues, kinds, holding or not, many
   views, slow frames, a long rest, any calm */
static void test_status_fits(void) {
  static const double ms[] = {0, 9.9, 12.3, 99.9, 1234.5};
  static const double rest[] = {0, 8, 25, 99};
  char buf[256];
  int cue, kind, hold, rot, i, views, longest = 0;
  double t;
  fresh(CUT_LIFT);
  for (t = DT; t < 30; t += DT) cut_feed(&S, t, 0.5, 0.5, 70, 0.2);
  for (cue = 0; cue < 4; cue++)
    for (kind = 0; kind < 2; kind++)
      for (hold = 0; hold < 2; hold++)
        for (rot = 0; rot < 2; rot++)
          for (views = 2; views <= 4; views++)
            for (i = 0; i < 5; i++) {
              S.kind = kind;
              S.cue = cue;
              S.active = rot;
              S.hold = hold ? 5 : 0;
              cut_status(buf, sizeof buf, &S, rot, views, ms[i], rest[i % 4]);
              if ((int) strlen(buf) > longest) longest = (int) strlen(buf);
              assert(strlen(buf) <= CUT_STATUS_MAX - 3);   /* with margin */
              assert(!hold || !rot || strstr(buf, "holding"));
              assert(strstr(buf, "calm 1.0"));
            }
  printf("PASS test_status_fits (longest %d)\n", longest);
}

/* a rotation starts only about 1 time in 3; a declined chance starts the
   rest, so it is not rolled again every frame */
static void test_enter_chance(void) {
  int tries, started = 0, declined = 0;
  double t;
  cut_enter_one_in = 3;
  for (tries = 0; tries < 600; tries++) {
    int entered = 0, k, n_enter = 0;
    fresh(CUT_LIFT);
    for (t = DT, k = 0; t < 4; t += DT) {
      int b = beat_at(t, 0.5);
      int r = cut_update(&S, t, 0.8, 0.0, b, 0, rnd);
      if (r == CUT_ENTER) { entered = 1; n_enter++; break; }
      if (!S.active && S.cool_until > t) {          /* declined */
        double t0 = t;
        declined++;
        assert(S.cool_until >= t0 + 20 && S.cool_until < t0 + 20 + 3);
        /* still intense for the whole rest: never a start, no re-roll */
        for (k = 0, t += DT; t < t0 + 19; t += DT, k++)
          assert(cut_update(&S, t, 0.8, 0.0, beat_at(t, 0.5), 0, rnd) ==
                 CUT_NONE);
        break;
      }
    }
    started += entered;
    assert(n_enter <= 1);
  }
  assert(started + declined == 600);
  assert(started > 150 && started < 250);   /* about a third */
  cut_enter_one_in = 1;
  printf("PASS test_enter_chance (%d of 600 started)\n", started);
}

/* ^F status when cut rotation is off */
static void test_status_off(void) {
  char buf[256];
  fresh(CUT_LIFT);
  cut_enabled = 0;
  cut_status(buf, sizeof buf, &S, 0, 0, 0, 0);
  assert(!strcmp(buf, "cut: off"));
  cut_enabled = 1;
  cut_status(buf, sizeof buf, &S, 0, 0, 0, 0);
  assert(strstr(buf, "armed"));
  printf("PASS test_status_off\n");
}

int main(void) {
  cut_enter_one_in = 1;     /* the other tests start at the first chance */
  test_enter_after_4_beats();
  test_enter_without_beats();
  test_no_flicker();
  test_leave_after_4_low_beats();
  test_leave_on_silence();
  test_refresh_cadence();
  test_refresh_hold();
  test_rest_after_leave();
  test_rate_cap();
  test_fast_tempo_rotates();
  test_note_strength();
  test_note_compressed();
  test_note_fallback();
  test_beat2();
  test_pick_two();
  test_phrase_pick();
  test_no_phrase_cue_until_ready();
  test_adaptive_bar_quiet_song();
  test_adaptive_bar_floor();
  test_adaptive_bar_cap();
  test_calm_value();
  test_calm_gap();
  test_bar_floor_calm();
  test_melt_settle();
  test_rotation_max();
  test_status_fits();
  test_enter_chance();
  test_status_off();
  return 0;
}

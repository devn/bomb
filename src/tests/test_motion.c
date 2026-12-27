/* tests for motion.c */
#include "../motion.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static analysis_t a;
static motion_t m;

static void start(double bpm) {
  memset(&a, 0, sizeof(a));
  memset(&m, 0, sizeof(m));
  a.tempo = bpm ? (bpm - 60) / 120 : 0;
  a.bass_rel = a.mid_rel = a.high_rel = 0.5;
  a.bass_att = a.mid_att = a.high_att = 0.5;
}

/* seconds between the zoom's upward zero crossings */
static double breath(double bpm, double fps) {
  double t, last = 0, first = -1, prev = 0;
  int n = 0;
  start(bpm);
  for (t = 0; t < 60; t += 1 / fps) {
    motion_step(&m, &a, 0, 1 / fps);
    if (prev < 0 && m.zoom >= 0) { if (first < 0) first = t; else n++; last = t; }
    prev = m.zoom;
  }
  assert(n > 0);
  return (last - first) / n;
}

/* a breath is 4, 8 or 16 beats, whichever takes 3.6 to 7.2 s */
static void test_breath_follows_tempo(void) {
  double bpm;
  for (bpm = 65; bpm <= 180; bpm += 5) {
    double s = breath(bpm, 80), beats = s * bpm / 60;
    double whole = beats < 6 ? 4 : beats < 12 ? 8 : 16;
    assert(s > 3.5 && s < 7.3);
    assert(fabs(beats - whole) < 0.1);
  }
  assert(breath(0, 80) > 4 && breath(0, 80) < 8);    /* no tempo yet */
  assert(fabs(breath(120, 30) - breath(120, 80)) < 0.1);
  puts("PASS test_breath_follows_tempo");
}

/* a tempo wavering about any value keeps the same number of beats */
static void test_wavering_tempo(void) {
  double bpm;
  for (bpm = 65; bpm <= 175; bpm++) {
    int i, beats;
    start(bpm);
    motion_step(&m, &a, 0, 1 / 80.0);
    beats = m.beats;
    for (i = 0; i < 400; i++) {
      a.tempo = (bpm + (i % 2 ? 2 : -2) - 60) / 120;
      motion_step(&m, &a, 0, 1 / 80.0);
      assert(m.beats == beats);
    }
  }
  puts("PASS test_wavering_tempo");
}

/* it goes both ways, by enough to see, and stays within bounds */
static void test_both_ways(void) {
  double z0 = 0, z1 = 0, r0 = 0, r1 = 0;
  int i;
  start(120);
  for (i = 0; i < 80 * 20; i++) {
    motion_step(&m, &a, 0, 1 / 80.0);
    z0 = fmin(z0, m.zoom); z1 = fmax(z1, m.zoom);
    r0 = fmin(r0, m.rot); r1 = fmax(r1, m.rot);
  }
  assert(z0 < -0.1 && z1 > 0.1 && r0 < -0.2 && r1 > 0.2);
  assert(z0 > -0.3 && z1 < 0.3 && r0 > -0.6 && r1 < 0.6);
  puts("PASS test_both_ways");
}

/* a tempo that jumps about changes the pace, never the place */
static void test_no_jumps(void) {
  double z, r;
  int i;
  start(120);
  motion_step(&m, &a, 0, 1 / 80.0);
  for (i = 0; i < 80 * 60; i++) {
    z = m.zoom; r = m.rot;
    a.tempo = i / 40 % 2 ? 0.95 : 0.05;
    a.high_att = i / 60 % 2;
    motion_step(&m, &a, 0, 1 / 80.0);
    assert(fabs(m.zoom - z) < 0.02 && fabs(m.rot - r) < 0.03);
  }
  puts("PASS test_no_jumps");
}

/* the bass pushes on the very frame it arrives */
static void test_bass_pushes_at_once(void) {
  motion_t n;
  start(120);
  motion_step(&m, &a, 0, 1 / 80.0);
  n = m;
  motion_step(&n, &a, 0, 1 / 80.0);
  a.bass_rel = 1;
  motion_step(&m, &a, 0, 1 / 80.0);
  assert(m.zoom - n.zoom > 0.2);
  puts("PASS test_bass_pushes_at_once");
}

static double sway(double high) {
  double r = 0;
  int i;
  start(120);
  a.high_att = high;
  for (i = 0; i < 80 * 20; i++) {
    motion_step(&m, &a, 0, 1 / 80.0);
    r = fmax(r, fabs(m.rot));
  }
  return r;
}

static void test_treble_widens_sway(void) {
  assert(sway(1) > 1.4 * sway(0.5));
  assert(sway(0) <= sway(0.5));
  puts("PASS test_treble_widens_sway");
}

static void test_still(void) {
  int i;
  start(120);
  a.bass_rel = 1;
  for (i = 0; i < 800; i++) {
    motion_step(&m, &a, 1, 1 / 80.0);
    assert(m.zoom == 0 && m.rot == 0);
  }
  puts("PASS test_still");
}

static void both(double how_far) {
  motion_step(&m, &a, 0, 1 / 80.0);
  motion_view(&m, &a, how_far, 1 / 80.0);
}

/* the turned picture still fills the window, whatever the music does */
static int covers(void) {
  double t = fabs(m.view_turn) * M_PI / 180;
  return m.view_zoom >= cos(t) + 1.6 * sin(t) - 1e-9;
}

static void test_view_breathes(void) {
  double z0 = 9, z1 = 0, t0 = 9, t1 = -9, z, t;
  int i;
  start(120);
  both(1);
  for (i = 0; i < 80 * 60; i++) {
    z = m.view_zoom; t = m.view_turn;
    a.high_att = i / 100 % 2;
    a.tempo = i / 700 % 2 ? 0.9 : 0.1;
    both(1);
    assert(covers());
    assert(fabs(m.view_zoom - z) < 0.004 && fabs(m.view_turn - t) < 0.08);
    if (i < 800) continue;
    z0 = fmin(z0, m.view_zoom); z1 = fmax(z1, m.view_zoom);
    t0 = fmin(t0, m.view_turn); t1 = fmax(t1, m.view_turn);
  }
  assert(z1 / z0 > 1.08 && z1 < 1.25);
  assert(t0 < -1 && t1 > 1 && t0 > -4 && t1 < 4);
  puts("PASS test_view_breathes");
}

static void test_view_rests(void) {
  int i;
  start(120);
  both(0);
  assert(m.view_zoom == 1 && m.view_turn == 0);
  for (i = 0; i < 800; i++) both(1);
  assert(m.view_zoom > 1.01);
  for (i = 0; i < 80 * 12; i++) { both(0); assert(covers()); }
  assert(m.view_zoom == 1 && m.view_turn == 0);       /* exactly */
  puts("PASS test_view_rests");
}

static unsigned seed = 7;
static int rnd(void) { return (int) ((seed = seed * 1103515245u + 12345) >> 8 & 0x7fffff); }

/* an hour in auto mode: the share of the time it moves */
static double share(double calm, int section_every) {
  motion_auto_t s;
  int i, on = 0, moving = 0, stay = 0, changes = 0;
  memset(&s, 0, sizeof s);
  for (i = 0; i < 80 * 3600; i++) {
    int strong = section_every && i % (80 * section_every) == 0;
    int was = on;
    on = motion_auto(&s, on, calm, strong, i % 640 == 0, 1 / 80.0, rnd);
    stay++;
    if (on != was) {
      changes++;
      assert(stay > 80 * 14 && stay < 80 * 90);   /* neither twitchy nor stuck */
      assert(strong || i % 640 == 0);             /* only at a musical moment */
      stay = 0;
    }
    moving += on;
  }
  assert(changes > 40);
  return moving / (80 * 3600.0);
}

static void test_auto_comes_and_goes(void) {
  double busy = share(0, 30), calm = share(1, 30);
  assert(busy > 0.25 && calm < 0.6 && calm > busy + 0.1);
  assert(share(0.5, 0) > 0.25);              /* no sections: phrases do */
  puts("PASS test_auto_comes_and_goes");
}

/* music with neither sections nor beats still gets some */
static void test_auto_without_beats(void) {
  motion_auto_t s;
  int i, on = 0, changes = 0;
  memset(&s, 0, sizeof s);
  for (i = 0; i < 80 * 600; i++) {
    int was = on;
    on = motion_auto(&s, on, 0.5, 0, 0, 1 / 80.0, rnd);
    changes += on != was;
  }
  assert(changes >= 6);
  puts("PASS test_auto_without_beats");
}

/* a flip turns one thing round: it slows, comes back faster, then settles */
static void test_flip_turns_round(void) {
  flips_t f;
  double can[FLIP_N] = { 0, 1, 0 }, low = 0, last = 1;
  int i;
  memset(&f, 0, sizeof f);
  assert(flips_step(&f, 0, 0, can, 1 / 80.0, rnd) == -1);
  assert(f.way[FLIP_SWAY] == 1 && f.way[FLIP_COLOR] == 1 && f.way[FLIP_TRAVEL] == 1);
  for (i = 0; i < 800; i++) flips_step(&f, 0, 0, can, 1 / 80.0, rnd);
  assert(flips_step(&f, 1, 0, can, 1 / 80.0, rnd) == FLIP_COLOR);
  last = f.way[FLIP_COLOR];
  for (i = 0; i < 800; i++) {
    flips_step(&f, 0, 0, can, 1 / 80.0, rnd);
    assert(fabs(f.way[FLIP_COLOR] - last) < 0.25);      /* glides */
    last = f.way[FLIP_COLOR];
    if (last < low) low = last;
    if (i == 40) assert(last < -0.5);                   /* round in half a second */
  }
  assert(low < -1.3 && low > -2.6 && last == -1);
  assert(f.way[FLIP_SWAY] == 1 && f.way[FLIP_TRAVEL] == 1);
  puts("PASS test_flip_turns_round");
}

/* a hit a second: flips stay apart, more so in calm music, take turns, and
   leave alone what isn't showing */
static void test_flips_spaced(void) {
  int calm, i, k, n[2] = { 0, 0 };
  for (calm = 0; calm < 2; calm++) {
    flips_t f;
    double can[FLIP_N] = { 1, 1, 0 }, t = 0, was = -9;
    int prev = -1;
    memset(&f, 0, sizeof f);
    for (i = 0; i < 80 * 120; i++, t += 1 / 80.0) {
      k = flips_step(&f, i % 80 == 0, calm, can, 1 / 80.0, rnd);
      if (k < 0) continue;
      assert(k != FLIP_TRAVEL && k != prev);
      assert(t - was > (calm ? 5.5 : 1.9));
      prev = k; was = t; n[calm]++;
    }
  }
  assert(n[0] > 30 && n[1] > 10 && n[1] < 0.6 * n[0]);
  {
    flips_t f;
    double none[FLIP_N] = { 0, 0, 0 };
    memset(&f, 0, sizeof f);
    for (i = 0; i < 1000; i++) assert(flips_step(&f, 1, 0, none, 1 / 80.0, rnd) == -1);
  }
  puts("PASS test_flips_spaced");
}

/* the sway goes back the way it came; the breath goes on */
static void test_sway_goes_back(void) {
  double r0, z0;
  int i;
  start(120);
  for (i = 0; i < 40; i++) motion_step(&m, &a, 0, 1 / 80.0);
  r0 = m.rot; z0 = m.zoom;
  for (i = 0; i < 20; i++) motion_step(&m, &a, 0, 1 / 80.0);
  assert(m.rot > r0 && m.zoom > z0);
  m.back = 2;                              /* all the way round */
  for (i = 0; i < 20; i++) motion_step(&m, &a, 0, 1 / 80.0);
  assert(fabs(m.rot - r0) < 1e-3 && m.zoom > z0);
  for (i = 0; i < 8000; i++) {
    motion_step(&m, &a, 0, 1 / 80.0);
    assert(fabs(m.rot) < 1 && m.rot == m.rot);
  }
  puts("PASS test_sway_goes_back");
}

int main(void) {
  test_breath_follows_tempo();
  test_wavering_tempo();
  test_both_ways();
  test_no_jumps();
  test_bass_pushes_at_once();
  test_treble_widens_sway();
  test_still();
  test_view_breathes();
  test_view_rests();
  test_flip_turns_round();
  test_flips_spaced();
  test_sway_goes_back();
  test_auto_comes_and_goes();
  test_auto_without_beats();
  return 0;
}

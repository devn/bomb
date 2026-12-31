/* the three voices (voices.c), heard through the whole analysis in made-up
   music whose right answer is known */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "analysis.h"
#include "voices.h"

#define SR 44100
static float mix[SR * 12];
static short pcm[SR * 12];
static void clear(void) { memset(mix, 0, sizeof mix); srand(1); }
static double hz(double note) { return 440 * pow(2, (note - 69) / 12); }

static void kick(double t, double v) {
  int i, at = (int) (t * SR);
  double ph = 0;
  for (i = 0; i < SR / 4; i++) {
    double s = (double) i / SR;
    ph += 2 * M_PI * (50 + 90 * exp(-s / 0.03)) / SR;
    mix[at + i] += (float) (v * sin(ph) * exp(-s / 0.08));
  }
}
static void hat(double t, double v) {
  int i, at = (int) (t * SR);
  double was = 0, was2 = 0;
  for (i = 0; i < SR / 12; i++) {
    double x = rand() / (double) RAND_MAX - 0.5, y = x - 2 * was + was2;
    was2 = was; was = x;
    mix[at + i] += (float) (v * 0.5 * y * exp(-i / (0.02 * SR)));
  }
}
/* a voice-like tone from note a to b, with overtones and soft ends */
static void tone(double t, double secs, double a, double b, double v) {
  int i, h, n = (int) (secs * SR), at = (int) (t * SR);
  double ph = 0;
  for (i = 0; i < n; i++) {
    double e = i < 800 ? i / 800.0 : n - i < 800 ? (n - i) / 800.0 : 1, s = 0;
    ph += 2 * M_PI * hz(a + (b - a) * i / n) / SR;
    for (h = 1; h <= 7; h++) s += sin(h * ph) / h;
    mix[at + i] += (float) (0.5 * v * e * s);
  }
}

static int kicks, hats, strokes;
static double kick_at[99], hat_at[99], line[2000];     /* line: 0 = no tune */
static void listen(double secs, double gain) {
  int i, k = 0, n = (int) (secs * SR);
  const voices_t *v = voices_get();
  for (i = 0; i < n; i++) {
    double x = mix[i] * gain * 32767;
    pcm[i] = (short) (x > 32767 ? 32767 : x < -32767 ? -32767 : x);
  }
  analysis_reset();
  analysis_init(SR);
  kicks = hats = 0;
  for (i = 0; i + 512 <= n; i += 512, k++) {
    analysis_feed(pcm + i, 512);
    if (v->kick > 0 && kicks < 99) kick_at[kicks++] = (i + 512.0) / SR;
    if (v->hat > 0 && hats < 99) hat_at[hats++] = (i + 512.0) / SR;
    line[k] = v->on ? v->note : 0;
    analysis_clear_events();
  }
  strokes = v->strokes;
}
static double at(double t) { return line[(int) (t * SR / 512)]; }

/* kicks and hats told apart, each on time, quiet or loud */
static void test_drums(void) {
  int i, g;
  clear();
  for (i = 0; i < 16; i++) kick(0.5 + i * 0.5, 0.7);
  for (i = 0; i < 16; i++) hat(0.75 + i * 0.5, 0.3);
  for (g = 0; g < 2; g++) {
    listen(9, g ? 0.12 : 1);
    assert(kicks == 16 && hats >= 15 && hats <= 18);
    for (i = 0; i < 16; i++) assert(kick_at[i] - (0.5 + i * 0.5) < 0.035 && kick_at[i] > 0.5 + i * 0.5);
    for (i = 1; i < hats; i++) {
      double off = fmod(hat_at[i] - 0.25, 0.5);
      assert(off < 0.045 || off > 0.495);
    }
  }
  puts("PASS drums");
}

static const double song[] = { 67, 69, 72, 71, 67, 64, 65, 67, 72, 76, 74, 72 };
#define SONG 12
static double right(double from) {        /* share of the time on the tune */
  double t;
  int ok = 0, n = 0;
  for (t = 0; t < SONG * 0.5; t += 0.012) {
    int i = (int) (t / 0.5);
    if (fmod(t, 0.5) < 0.07 || fmod(t, 0.5) > 0.42) continue;
    n++;
    ok += fabs(at(from + t) - song[i]) < 0.5;
  }
  return (double) ok / n;
}

static void test_tune(void) {
  int i;
  clear();
  for (i = 0; i < SONG; i++) tone(1 + i * 0.5, 0.48, song[i], song[i], 0.4);
  listen(8, 1);
  assert(right(1) > 0.97 && at(0.5) == 0 && at(7.7) == 0);
  assert(strokes >= 10 && strokes <= 14);
  listen(8, 0.1);
  assert(right(1) > 0.95);
  puts("PASS tune");
}

/* over a bass line, a chord, kicks and hats */
static void test_tune_in_a_band(void) {
  int i;
  clear();
  for (i = 0; i < SONG; i++) tone(1 + i * 0.5, 0.48, song[i], song[i], 0.35);
  for (i = 0; i < 6; i++) {
    tone(1 + i, 0.95, 36 + (i % 3) * 5, 36 + (i % 3) * 5, 0.35);
    tone(1 + i, 0.95, 55, 55, 0.05); tone(1 + i, 0.95, 60, 60, 0.05); tone(1 + i, 0.95, 64, 64, 0.05);
  }
  for (i = 0; i < 12; i++) { kick(1 + i * 0.5, 0.5); hat(1.25 + i * 0.5, 0.15); }
  listen(8, 0.7);
  printf("in a band: on the tune %.0f%% of the time, %d kicks, %d hats\n", 100 * right(1), kicks, hats);
  assert(right(1) > 0.8);
  assert(kicks >= 10 && kicks <= 16 && hats >= 10);
  puts("PASS tune_in_a_band");
}

/* a slide is one stroke, followed all the way */
static void test_slide(void) {
  double t;
  clear();
  tone(1, 2, 60, 72, 0.4);
  listen(4, 1);
  for (t = 0.2; t < 1.9; t += 0.1) assert(fabs(at(1 + t) - (60 + 6 * t)) < 0.6);
  assert(strokes == 1);
  puts("PASS slide");
}

static void test_noise_has_no_tune(void) {
  int i, on = 0;
  clear();
  for (i = 0; i < SR * 5; i++) mix[i] = (float) (0.4 * (rand() / (double) RAND_MAX - 0.5));
  listen(5, 1);
  for (i = 0; i < 400; i++) on += line[i] != 0;
  printf("noise: a tune %.0f%% of the time\n", on / 4.0);
  assert(on < 60);
  puts("PASS noise_has_no_tune");
}

int main(void) {
  test_drums();
  test_tune();
  test_tune_in_a_band();
  test_slide();
  test_noise_has_no_tune();
  return 0;
}

/* tests for analysis.c: feed generated audio, check the features */
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <math.h>
#include "../analysis.h"
#include "siggen.h"

#define HOP 512
#define CHUNKS(sec) ((int) ((sec) * SG_RATE / HOP))

static short buf[HOP];

static int finite01(double v) { return v == v && v >= 0.0 && v <= 1.0; }

static void check_ranges(const analysis_t *a) {
  assert(finite01(a->level));
  assert(finite01(a->intensity));
  assert(finite01(a->density));
  assert(finite01(a->brightness));
  assert(finite01(a->pitch));
  assert(finite01(a->bass) && finite01(a->mid) && finite01(a->high));
}

static void fresh(void) {
  analysis_reset();
  analysis_init(SG_RATE);
}

static void test_analysis_silence(void) {
  int i;
  const analysis_t *a;
  fresh();
  for (i = 0; i < CHUNKS(10); i++) {
    gen_silence(buf, HOP);
    analysis_feed(buf, HOP);
    a = analysis_get();
    check_ranges(a);
    assert(a->n_notes == 0);
  }
  assert(analysis_get()->intensity <= 0.05);
  puts("PASS test_analysis_silence");
}

static void test_analysis_swell(void) {
  int i, n = CHUNKS(20);
  double prev = -1, at30 = 0, at20 = 0, at39 = 0;
  long t = 0;
  fresh();
  for (i = 0; i < 2 * n + CHUNKS(4); i++) {
    double frac = i < n ? (double) i / n : i < 2 * n ? (double) (2 * n - i) / n : 0;
    double amp = 500 + frac * 19500, phase;
    int k;
    for (k = 0; k < HOP; k++, t++) {
      phase = 2 * M_PI * 440.0 * t / SG_RATE;
      buf[k] = (short) (amp * sin(phase));
    }
    analysis_feed(buf, HOP);
    {
      double v = analysis_get()->intensity;
      check_ranges(analysis_get());
      if (prev >= 0) assert(fabs(v - prev) <= 0.02);
      prev = v;
      if (i == CHUNKS(30)) at30 = v;
      if (i == n - 1) at20 = v;
      at39 = v;   /* last value: 4 s back at the starting level */
    }
  }
  printf("  swell: 20s %.2f  30s %.2f  end %.2f\n", at20, at30, at39);
  assert(at20 >= 0.8);
  assert(at30 < at20);
  assert(at39 <= 0.3);
  puts("PASS test_analysis_swell");
}

static void test_analysis_brightness(void) {
  int i, n = CHUNKS(10), m = 0;
  double st = 0, low = 0, high = 0;
  unsigned seed = 1;
  fresh();
  for (i = 0; i < 2 * n; i++) {
    if (i < n) gen_lowpass_noise(buf, HOP, 8000, 300, &st, &seed);
    else gen_highpass_noise(buf, HOP, 8000, 4000, &st, &seed);
    analysis_feed(buf, HOP);
    check_ranges(analysis_get());
    if (i >= n - CHUNKS(3) && i < n) low += analysis_get()->brightness, m++;
    if (i >= 2 * n - CHUNKS(3)) high += analysis_get()->brightness;
  }
  low /= m; high /= m;
  printf("  brightness: low %.2f  high %.2f\n", low, high);
  assert(high - low >= 0.4);
  puts("PASS test_analysis_brightness");
}

static void test_analysis_clipping(void) {
  int i, k;
  long t = 0;
  fresh();
  for (i = 0; i < CHUNKS(10); i++) {
    for (k = 0; k < HOP; k++, t++)
      buf[k] = ((t / 50) & 1) ? 32767 : -32767;
    analysis_feed(buf, HOP);
    check_ranges(analysis_get());
  }
  puts("PASS test_analysis_clipping");
}

static void test_analysis_bands_passthrough(void) {
  const analysis_t *a;
  fresh();
  analysis_set_bands(0.2, 0.5, 0.9);
  a = analysis_get();
  assert(fabs(a->bass - 0.2) < 1e-9);
  assert(fabs(a->mid - 0.5) < 1e-9);
  assert(fabs(a->high - 0.9) < 1e-9);
  puts("PASS test_analysis_bands_passthrough");
}

int main(void) {
  test_analysis_silence();
  test_analysis_swell();
  test_analysis_brightness();
  test_analysis_clipping();
  test_analysis_bands_passthrough();
  return 0;
}

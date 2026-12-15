/* the slow, partial auto-gain on the sound input */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "autogain.h"

#define RATE 44100
#define BLK 256

static double ph = 0;

/* a sine of the given RMS level in dBFS, one block */
static void sine_block(short *b, double db) {
  double a = pow(10.0, db / 20.0) * 1.41421356;
  int i;
  for (i = 0; i < BLK; i++) {
    ph += 2 * M_PI * 440.0 / RATE;
    b[i] = (short) floor(a * 32768.0 * sin(ph) + 0.5);
  }
}

static double rms_db(const short *b, int n) {
  double s = 0;
  int i;
  for (i = 0; i < n; i++) s += (b[i] / 32768.0) * (b[i] / 32768.0);
  return 10.0 * log10(s / n + 1e-20);
}

/* run secs of a steady level; returns the output level of the last block */
static double run(autogain_t *g, double db, double secs) {
  short in[BLK], out[BLK];
  int i, n = (int) (secs * RATE / BLK);
  for (i = 0; i < n; i++) { sine_block(in, db); autogain_block(g, in, BLK, out); }
  return rms_db(out, BLK);
}

static void test_settles_partial(void) {
  autogain_t g;
  double o;
  autogain_init(&g);
  o = run(&g, -50.0, 60.0);
  printf("  -50 in settles to %.2f dBFS out\n", o);
  assert(fabs(o - -27.5) < 0.6);
  autogain_init(&g);
  o = run(&g, -20.0, 60.0);
  assert(fabs(o - -20.0) < 0.3);               /* at target: no change */
  printf("PASS test_settles_partial\n");
}

static void test_silence_holds(void) {
  autogain_t g;
  short in[BLK], out[BLK];
  double gain0;
  int i;
  autogain_init(&g);
  run(&g, -50.0, 60.0);
  gain0 = autogain_db(&g);
  assert(gain0 > 20.0);
  for (i = 0; i < 100 * RATE / BLK; i++) {     /* 100 s below -70 */
    sine_block(in, -75.0);
    autogain_block(&g, in, BLK, out);
    /* silence stays silence: never boosted above its raw level */
    assert(rms_db(out, BLK) < -70.0);
  }
  assert(fabs(autogain_db(&g) - gain0) < 1e-9);  /* held */
  /* true digital silence */
  for (i = 0; i < BLK; i++) in[i] = 0;
  autogain_block(&g, in, BLK, out);
  for (i = 0; i < BLK; i++) assert(out[i] == 0);
  /* a fresh start never boosts silence either */
  autogain_init(&g);
  for (i = 0; i < 20 * RATE / BLK; i++) {
    sine_block(in, -80.0);
    autogain_block(&g, in, BLK, out);
  }
  assert(fabs(autogain_db(&g)) < 1e-9);
  /* music resumes: follows again from where it was held */
  run(&g, -50.0, 5.0);
  assert(autogain_db(&g) > 20.0);
  printf("PASS test_silence_holds\n");
}

static void test_step_up_adapts(void) {
  autogain_t g;
  double o;
  autogain_init(&g);
  run(&g, -50.0, 60.0);
  /* the volume goes up 30 dB: -20 raw */
  o = run(&g, -20.0, 1.0);
  printf("  +30 dB step: 1 s after: %.1f out\n", o);
  o = run(&g, -20.0, 9.0);
  printf("  +30 dB step: 10 s after: %.1f out (settled value -20)\n", o);
  assert(autogain_db(&g) < 6.0);               /* 80% of the 22 dB gone */
  printf("PASS test_step_up_adapts\n");
}

static void test_step_down_slow(void) {
  autogain_t g;
  double o;
  autogain_init(&g);
  run(&g, -20.0, 60.0);
  o = run(&g, -50.0, 2.0);                     /* a big drop still shows */
  assert(o < -44.0);
  o = run(&g, -50.0, 120.0);
  assert(fabs(o - -27.5) < 0.6);
  printf("PASS test_step_down_slow\n");
}

static void test_clamps(void) {
  autogain_t g;
  short in[BLK], out[BLK];
  int i;
  autogain_init(&g);
  run(&g, -69.0, 200.0);                       /* gain wants +38: clamp +30 */
  assert(fabs(autogain_db(&g) - 30.0) < 1e-6);
  autogain_init(&g);
  run(&g, -3.5, 200.0);                        /* loud: wants -12: clamp */
  assert(autogain_db(&g) >= -12.0 - 1e-6);
  autogain_init(&g);
  run(&g, -3.5, 200.0);
  assert(fabs(autogain_db(&g) - -12.0) < 1e-6);
  /* the output clamps to 16 bits, no wraparound */
  autogain_init(&g);
  run(&g, -69.0, 200.0);                       /* gain +30 */
  for (i = 0; i < BLK; i++) in[i] = (i & 1) ? 30000 : -30000;
  autogain_block(&g, in, BLK, out);
  for (i = 0; i < BLK; i++) assert(out[i] == ((i & 1) ? 32767 : -32768));
  printf("PASS test_clamps\n");
}

static void test_off(void) {
  autogain_t g;
  short in[BLK], out[BLK];
  int i;
  autogain_init(&g);
  g.off = 1;
  sine_block(in, -50.0);
  autogain_block(&g, in, BLK, out);
  for (i = 0; i < BLK; i++) assert(out[i] == in[i]);
  assert(autogain_db(&g) == 0.0);
  printf("PASS test_off\n");
}

int main(void) {
  test_settles_partial();
  test_silence_holds();
  test_step_up_adapts();
  test_step_down_slow();
  test_clamps();
  test_off();
  return 0;
}

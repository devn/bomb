/* test signal generators, 44100 Hz mono 16-bit */
#include <math.h>
#include <string.h>

#define SG_RATE 44100

static short sg_clip(double v) {
  if (v > 32767) v = 32767;
  if (v < -32768) v = -32768;
  return (short) v;
}

static void gen_silence(short *buf, int n) {
  int i;
  for (i = 0; i < n; i++) buf[i] = 0;
}

static void gen_sine(short *buf, int n, double hz, double amp, double *phase) {
  int i;
  for (i = 0; i < n; i++) {
    buf[i] = sg_clip(amp * sin(*phase));
    *phase += 2 * M_PI * hz / SG_RATE;
    if (*phase > 2 * M_PI) *phase -= 2 * M_PI;
  }
}

/* uniform white noise in -amp..amp from a small LCG */
static double sg_rand(unsigned *seed) {
  *seed = *seed * 1103515245u + 12345u;
  return ((*seed >> 8) & 0xffff) / 32768.0 - 1.0;
}

static void gen_noise(short *buf, int n, double amp, unsigned *seed) {
  int i;
  for (i = 0; i < n; i++) buf[i] = sg_clip(amp * sg_rand(seed));
}

/* noise through 4 cascaded one-pole low-passes (24 dB/octave), like a
   dark instrument; state must point at 4 doubles */
static void gen_lowpass_noise(short *buf, int n, double amp, double cutoff,
                              double *state, unsigned *seed) {
  double a = 1 - exp(-2 * M_PI * cutoff / SG_RATE);
  int i, k;
  for (i = 0; i < n; i++) {
    double x = sg_rand(seed);
    for (k = 0; k < 4; k++) { state[k] += a * (x - state[k]); x = state[k]; }
    buf[i] = sg_clip(amp * 4 * x);
  }
}

/* noise minus its 4-pole low-passed self: a bright, hissy signal */
static void gen_highpass_noise(short *buf, int n, double amp, double cutoff,
                               double *state, unsigned *seed) {
  double a = 1 - exp(-2 * M_PI * cutoff / SG_RATE);
  int i, k;
  for (i = 0; i < n; i++) {
    double x = sg_rand(seed), y = x;
    for (k = 0; k < 4; k++) { state[k] += a * (y - state[k]); y = state[k]; }
    buf[i] = sg_clip(amp * (x - y));
  }
}

/* a sine that turns on for on_ms and off for off_ms, with a short
   attack and decay; t counts samples across calls */
static void gen_tone_burst(short *buf, int n, double hz, double amp,
                           double on_ms, double off_ms, long *t) {
  long period = (long) ((on_ms + off_ms) * SG_RATE / 1000);
  long on = (long) (on_ms * SG_RATE / 1000);
  int i;
  for (i = 0; i < n; i++, (*t)++) {
    long k = *t % period;
    double env = 0;
    if (k < on) {
      double att = k / (0.005 * SG_RATE), dec = (on - k) / (0.02 * SG_RATE);
      env = att < 1 ? att : 1;
      if (dec < env) env = dec;
    }
    buf[i] = sg_clip(amp * env * sin(2 * M_PI * hz * *t / SG_RATE));
  }
}

/* a slow, soft solo piano, without a beat: sample i (count up from 0) of
   single notes 0.5 to 2 s apart that die away */
static double gen_piano(long i, int reset) {
  static const int scale[] = { 48, 52, 55, 57, 60, 62, 64, 67, 69, 72, 74, 76 };
  static struct { double f, v; long at; } n[4];
  static long due = 0;
  static int k = 0;
  static unsigned r = 5;
  double x = 0;
  int j, h;
  if (reset) { memset(n, 0, sizeof n); due = i; k = 0; r = 5; }
  if (i >= due) {
    r = r * 1103515245u + 12345;
    n[k].f = 440 * pow(2, (scale[(r >> 16) % 12] - 69) / 12.0);
    r = r * 1103515245u + 12345;
    n[k].v = 0.4 + 0.6 * ((r >> 16) % 1000) / 1000;
    n[k].at = i;
    k = (k + 1) % 4;
    r = r * 1103515245u + 12345;
    due = i + (long) (SG_RATE * (0.5 + 1.5 * ((r >> 16) % 1000) / 1000));
  }
  for (j = 0; j < 4; j++) {
    double t = (i - n[j].at) / (double) SG_RATE;
    if (n[j].v == 0 || t > 4) continue;
    for (h = 1; h <= 4; h++)
      x += n[j].v / (h * h) * exp(-t * (1.2 + 0.5 * h)) * (1 - exp(-t / 0.004)) *
           sin(2 * M_PI * n[j].f * h * t);
  }
  return x / 2;
}

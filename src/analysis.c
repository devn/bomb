/*
    analysis.c: turns sound input into smoothed 0..1 features and one-shot
    events for sound patches (patch.c).  Loudness and tone come from our
    own FFT; notes, onsets, pitch, density and sections need aubio
    (HAVE_AUBIO).

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include <math.h>
#include <string.h>
#include "analysis.h"

#define HOP 512
#define WIN 2048
#define WIN_LOG2 11

static int rate = 44100;
static int inited = 0;
static analysis_t an;
static int sens = 0;

/* input buffering: the last WIN samples, and samples since the last hop */
static float win[WIN];
static int pending = 0;

/* intensity */
static double env_db, lo_db, hi_db;
static int env_started = 0;

/* brightness */
static float fre[WIN], fim[WIN], hann[WIN];

static double clamp01(double v) {
  if (!(v > 0.0)) return 0.0;     /* also catches NaN */
  return v > 1.0 ? 1.0 : v;
}

/* one-pole smoothing coefficient for a time constant in seconds */
static double coef(double tau) {
  return 1.0 - exp(-(double) HOP / (rate * tau));
}

static void fft(float *re, float *im) {
  int i, j, k, len;
  for (i = 1, j = 0; i < WIN; i++) {         /* bit reversal */
    int bit = WIN >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (len = 2; len <= WIN; len <<= 1) {
    double ang = -2.0 * M_PI / len;
    float wr = (float) cos(ang), wi = (float) sin(ang);
    for (i = 0; i < WIN; i += len) {
      float cr = 1.0f, ci = 0.0f;
      for (k = 0; k < len / 2; k++) {
        int a = i + k, b = i + k + len / 2;
        float xr = re[b] * cr - im[b] * ci;
        float xi = re[b] * ci + im[b] * cr;
        float t;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr;        im[a] += xi;
        t = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = t;
      }
    }
  }
}

#ifdef HAVE_AUBIO
static void aubio_hop(const float *hop);
static void aubio_setup(void);
static void aubio_teardown(void);
#endif

void analysis_init(int r) {
  int i;
  if (inited) return;
  rate = r > 0 ? r : 44100;
  for (i = 0; i < WIN; i++)
    hann[i] = (float) (0.5 - 0.5 * cos(2.0 * M_PI * i / (WIN - 1)));
#ifdef HAVE_AUBIO
  aubio_setup();
#endif
  inited = 1;
}

void analysis_reset(void) {
#ifdef HAVE_AUBIO
  if (inited) aubio_teardown();
#endif
  memset(&an, 0, sizeof(an));
  memset(win, 0, sizeof(win));
  pending = 0;
  env_started = 0;
  env_db = lo_db = hi_db = -100;
  inited = 0;
}

/* loudness envelope against an adaptive range of the recent music */
static void update_intensity(double rms) {
  double db = 20.0 * log10(rms + 1e-9);
  double up = 0.15 * HOP / rate;              /* dB per hop: 0.15 dB/s */
  if (db < -70.0) {                           /* silence */
    an.intensity *= 1.0 - coef(2.0);
    return;
  }
  if (!env_started) {
    env_db = lo_db = db;
    hi_db = db;
    env_started = 1;
  }
  env_db += (db - env_db) * coef(db > env_db ? 1.5 : 3.0);
  if (env_db < lo_db) lo_db = env_db; else lo_db += up;
  if (env_db > hi_db) hi_db = env_db; else hi_db -= up;
  if (lo_db > env_db) lo_db = env_db;
  if (hi_db < env_db) hi_db = env_db;
  {
    double range = hi_db - lo_db, lo = lo_db;
    if (range < 12.0) range = 12.0;
    an.intensity = clamp01((env_db - lo) / range);
  }
}

/* power-weighted spectral centroid, log-scaled: 200 Hz -> 0, 8 kHz -> 1 */
static void update_brightness(void) {
  int i, k0, k1;
  double sw = 0, s = 0, c, b;
  for (i = 0; i < WIN; i++) { fre[i] = win[i] * hann[i]; fim[i] = 0; }
  fft(fre, fim);
  k0 = (int) (40.0 * WIN / rate) + 1;
  k1 = (int) (16000.0 * WIN / rate);
  if (k1 > WIN / 2) k1 = WIN / 2;
  for (i = k0; i < k1; i++) {
    double m = (double) fre[i] * fre[i] + (double) fim[i] * fim[i];  /* power */
    s += m;
    sw += m * i;
  }
  if (s < 1e-6) return;                      /* hold through silence */
  c = sw / s * rate / WIN;
  b = clamp01(log(c / 200.0) / log(8000.0 / 200.0));
  an.brightness += (b - an.brightness) * coef(1.5);
  an.brightness = clamp01(an.brightness);
}

static void hop(void) {
  int i;
  double s2 = 0;
  const float *h = win + WIN - HOP;
  for (i = 0; i < HOP; i++) s2 += (double) h[i] * h[i];
  an.level = clamp01(sqrt(s2 / HOP));
  update_intensity(sqrt(s2 / HOP));
  update_brightness();
#ifdef HAVE_AUBIO
  aubio_hop(h);
#endif
}

void analysis_feed(const short *s, int n) {
  int i;
  if (!inited) analysis_init(rate);
  for (i = 0; i < n; i++) {
    win[WIN - HOP + pending] = s[i] / 32768.0f;
    if (++pending == HOP) {
      hop();
      memmove(win, win + HOP, (WIN - HOP) * sizeof(float));
      pending = 0;
    }
  }
}

void analysis_set_bands(double bass, double mid, double high) {
  an.bass = clamp01(bass);
  an.mid = clamp01(mid);
  an.high = clamp01(high);
}

void analysis_note_beat(void) { an.beat = 1; }

void analysis_set_sensitivity(int s) {
  sens = s < -5 ? -5 : s > 5 ? 5 : s;
}

const analysis_t *analysis_get(void) { return &an; }

void analysis_clear_events(void) {
  an.n_notes = 0;
  an.onset = an.beat = an.section = 0;
}

int analysis_has_aubio(void) {
#ifdef HAVE_AUBIO
  return 1;
#else
  return 0;
#endif
}

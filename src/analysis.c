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
    /* half relative to the recent range (at least 12 dB wide, ending at
       the recent peak), half absolute (-50 dBFS -> 0, -10 dBFS -> 1), so
       steady loud music reads high and a quiet piece still moves */
    double lo = lo_db < hi_db - 12.0 ? lo_db : hi_db - 12.0;
    double rel = clamp01((env_db - lo) / (hi_db - lo));
    double absl = clamp01((env_db + 50.0) / 40.0);
    /* the relative half fades out below -40 dBFS, so a muted input or
       room noise (which becomes its own "recent peak") reads calm */
    double gate = clamp01((env_db + 60.0) / 20.0);
    an.intensity = clamp01(0.5 * rel * gate + 0.5 * absl);
  }
}

/* spectral centroid, log-scaled: 200 Hz -> 0, 8 kHz -> 1 */
static void update_brightness(void) {
  int i, k0, k1;
  double sw = 0, s = 0, c, b;
  for (i = 0; i < WIN; i++) { fre[i] = win[i] * hann[i]; fim[i] = 0; }
  fft(fre, fim);
  k0 = (int) (40.0 * WIN / rate) + 1;
  k1 = (int) (16000.0 * WIN / rate);
  if (k1 > WIN / 2) k1 = WIN / 2;
  for (i = k0; i < k1; i++) {
    double m = sqrt((double) fre[i] * fre[i] + (double) fim[i] * fim[i]);
    s += m;
    sw += m * i;
  }
  if (s < 1e-3) return;                      /* hold through silence */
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

/* ---- aubio: notes, onsets, pitch, density, sections ------------------ */

#ifdef HAVE_AUBIO
#include <aubio/aubio.h>

static aubio_notes_t *notes_o;
static aubio_onset_t *onset_o;
static aubio_pitch_t *pitch_o;
static fvec_t *in_v, *notes_v, *onset_v, *pitch_v;

/* density: onset times (in hops) over the last DENS_SEC seconds */
#define DENS_SEC 4.0
#define DENS_MAX 256
static long onset_hops[DENS_MAX];
static int onset_head = 0, onset_count = 0;
static long hop_no = 0;

/* sections: short and long means of (intensity, density, brightness) */
static double short_m[3], long_m[3];
static int means_started = 0;
static long over_since = -1, last_section = 0, first_sound = 0;

static double onset_threshold(void) { return 0.3 * pow(1.3, -sens); }

static void aubio_setup(void) {
  in_v = new_fvec(HOP);
  notes_v = new_fvec(3);
  onset_v = new_fvec(1);
  pitch_v = new_fvec(1);
  notes_o = new_aubio_notes("default", WIN, HOP, rate);
  onset_o = new_aubio_onset("specflux", WIN, HOP, rate);
  pitch_o = new_aubio_pitch("yinfft", WIN, HOP, rate);
  if (onset_o) {
    aubio_onset_set_threshold(onset_o, onset_threshold());
    aubio_onset_set_silence(onset_o, -70);
  }
  if (pitch_o) {
    aubio_pitch_set_unit(pitch_o, "midi");
    aubio_pitch_set_silence(pitch_o, -70);
  }
  if (notes_o) aubio_notes_set_silence(notes_o, -70);
  onset_head = onset_count = 0;
  hop_no = 0;
  means_started = 0;
  over_since = -1;
  last_section = 0;
}

static void aubio_teardown(void) {
  if (notes_o) del_aubio_notes(notes_o);
  if (onset_o) del_aubio_onset(onset_o);
  if (pitch_o) del_aubio_pitch(pitch_o);
  if (in_v) del_fvec(in_v);
  if (notes_v) del_fvec(notes_v);
  if (onset_v) del_fvec(onset_v);
  if (pitch_v) del_fvec(pitch_v);
  notes_o = 0; onset_o = 0; pitch_o = 0;
  in_v = notes_v = onset_v = pitch_v = 0;
}

static void update_density(int onset) {
  long window = (long) (DENS_SEC * rate / HOP);
  double per_sec, d;
  if (onset) {
    onset_hops[onset_head] = hop_no;
    onset_head = (onset_head + 1) % DENS_MAX;
    if (onset_count < DENS_MAX) onset_count++;
  }
  /* drop onsets older than the window */
  while (onset_count > 0) {
    int oldest = (onset_head - onset_count + DENS_MAX) % DENS_MAX;
    if (hop_no - onset_hops[oldest] < window) break;
    onset_count--;
  }
  per_sec = onset_count / DENS_SEC;
  d = clamp01(per_sec / 8.0);
  an.density += (d - an.density) * coef(0.5);
  an.density = clamp01(an.density);
}

static void update_sections(void) {
  double v[3], d = 0, threshold = 0.25 * pow(1.3, -sens);
  int i;
  if (an.level < 1e-4) return;              /* no sections in silence */
  v[0] = an.intensity; v[1] = an.density; v[2] = an.brightness;
  if (!means_started) {
    for (i = 0; i < 3; i++) short_m[i] = long_m[i] = v[i];
    means_started = 1;
    last_section = first_sound = hop_no;
  }
  for (i = 0; i < 3; i++) {
    short_m[i] += (v[i] - short_m[i]) * coef(4.0);
    long_m[i] += (v[i] - long_m[i]) * coef(30.0);
    d += (short_m[i] - long_m[i]) * (short_m[i] - long_m[i]);
  }
  d = sqrt(d);
  if (d <= threshold) { over_since = -1; return; }
  if (over_since < 0) over_since = hop_no;
  if ((hop_no - first_sound) * HOP >= 25 * rate &&
      (hop_no - over_since) * HOP >= 2 * rate &&
      (hop_no - last_section) * HOP >= 20 * rate) {
    an.section = 1;
    last_section = hop_no;
    over_since = -1;
    for (i = 0; i < 3; i++) long_m[i] = short_m[i];
  }
}

static void aubio_hop(const float *h) {
  int i, onset = 0;
  if (!in_v) return;
  hop_no++;
  for (i = 0; i < HOP; i++) in_v->data[i] = h[i];
  if (onset_o) {
    aubio_onset_set_threshold(onset_o, onset_threshold());
    aubio_onset_do(onset_o, in_v, onset_v);
    if (onset_v->data[0] != 0) { onset = 1; an.onset = 1; }
  }
  update_density(onset);
  if (notes_o) {
    aubio_notes_do(notes_o, in_v, notes_v);
    if (notes_v->data[0] > 0 && an.n_notes < AN_MAX_NOTES) {
      an.notes[an.n_notes].pitch = clamp01((notes_v->data[0] - 36.0) / 60.0);
      an.notes[an.n_notes].vel = clamp01(notes_v->data[1] / 127.0);
      an.pitch = an.notes[an.n_notes].pitch;   /* a note sets the pitch */
      an.n_notes++;
    }
  }
  if (pitch_o) {
    aubio_pitch_do(pitch_o, in_v, pitch_v);
    if (aubio_pitch_get_confidence(pitch_o) > 0.4 && pitch_v->data[0] > 0) {
      double p = clamp01((pitch_v->data[0] - 36.0) / 60.0);
      an.pitch += (p - an.pitch) * coef(0.2);
      an.pitch = clamp01(an.pitch);
    }
  }
  update_sections();
}
#endif

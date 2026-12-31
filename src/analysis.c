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
#include "voices.h"
#ifdef HAVE_BTRACK
#include "btrack_c.h"
#endif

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

static void fft_n(float *re, float *im, int n) {
  int i, j, k, len;
  for (i = 1, j = 0; i < n; i++) {         /* bit reversal */
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (len = 2; len <= n; len <<= 1) {
    double ang = -2.0 * M_PI / len;
    float wr = (float) cos(ang), wi = (float) sin(ang);
    for (i = 0; i < n; i += len) {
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

static void fft(float *re, float *im) { fft_n(re, im, WIN); }

long aubio_beats = 0;          /* aubio's beats, counted for -tune */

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
#ifdef HAVE_BTRACK
  btrack_init(HOP);
#endif
  inited = 1;
}

static long silent_hops = 0;   /* hops below -60 dBFS in a row */
static double long_db = -100;  /* the last ~12 s's level */
static int long_started = 0;
static double long60_db = -100; /* the last ~minute's level */
static double loud60 = 0;
static void percussive_reset(void);
static void beatless_reset(void);

void analysis_reset(void) {
#ifdef HAVE_AUBIO
  if (inited) aubio_teardown();
#endif
  memset(&an, 0, sizeof(an));
  memset(win, 0, sizeof(win));
  pending = 0;
  env_started = 0;
  env_db = lo_db = hi_db = -100;
  long_db = -100;
  long_started = 0;
  long60_db = -100;
  loud60 = 0;
  silent_hops = 0;
  percussive_reset();
  beatless_reset();
  inited = 0;
}

/* loudness envelope against an adaptive range of the recent music */
static void update_intensity(double rms) {
  double db = 20.0 * log10(rms + 1e-9);
  double up = 0.15 * HOP / rate;              /* dB per hop: 0.15 dB/s */
  if (db < -70.0) {                           /* silence */
    an.intensity *= 1.0 - coef(2.0);
    loud60 *= 1.0 - coef(1.0);       /* a bit quicker: 2 s must read calm */
    an.stretch *= 1.0 - coef(1.0);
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
    /* relative to the song's own recent past: the last few
       seconds against the last ~12 s, 0.5 = as loud as usual,
       10 dB louder -> 1, 10 dB quieter -> 0.  so how loudly a track was
       mastered doesn't matter, and builds and breakdowns still show.
       below -40 dBFS it fades out: a muted input is calm (room noise only
       if the auto-gain hasn't lifted it: autogain.h) */
    double gate = clamp01((env_db + 60.0) / 20.0);
    if (!long_started) { long_db = long60_db = env_db; long_started = 1; }
    long_db += (env_db - long_db) * coef(12.0);
    long60_db += (env_db - long60_db) * coef(60.0);
    loud60 = clamp01(gate * (0.5 + (env_db - long60_db) / 20.0));
    /* density is last hop's (update_density runs after this); without
       aubio it isn't measured, so loudness alone decides */
#ifdef HAVE_AUBIO
    an.stretch = clamp01(0.7 * loud60 + 0.3 * an.density);
#else
    an.stretch = loud60;
#endif
    an.intensity = clamp01(gate * (0.5 + (env_db - long_db) / 20.0));
  }
}

/* ---- drums only: harmonic-percussive separation ----------------------
   Drums are short and spread across frequencies; keys, horns and voices
   are sustained at a few pitches.  So, per bin, a median across nearby
   frequencies estimates the percussive part and a median over recent hops
   the harmonic part; a soft mask keeps the percussive share, and the rise
   in that (spectral flux) is the drums-only onset strength.  It drives
   the onset events and, with BTrack, the beat.  (Fitzgerald 2010.) */

static int resting(void);
static void update_bands_rel(void);
static void jump_reset(void);

#define HP_K 256          /* bins used: up to about 11 kHz */
#define HP_T 9            /* hops of history for the harmonic median */
#define HP_F 6            /* bins each side for the percussive median */
static float hp_hist[HP_T][HP_K], hp_mag[HP_K], hp_prev[HP_K];
static int hp_head = 0;
static double perc_odf = 0, odf_mean = 0;
static long hops_since_onset = 1000;
long perc_onsets = 0, btrack_beats = 0;   /* counted, for -tune */
static double btrack_bpm_v = 0;

static float median(float *v, int n) {
  int i, j;
  for (i = 1; i < n; i++) {               /* insertion sort: n is small */
    float x = v[i];
    for (j = i - 1; j >= 0 && v[j] > x; j--) v[j + 1] = v[j];
    v[j + 1] = x;
  }
  return v[n / 2];
}

/* call after the fft in update_brightness, while fre/fim hold it */
/* drums use their own short window of the newest DWIN samples: a hit
   reaches its middle (where the taper lets it count) in ~12 ms, against
   ~23 ms for the main 2048-sample window.  bins are 43 Hz wide, plenty
   for telling drums from notes */
#define DWIN 1024
static float dre[DWIN], dim_[DWIN], dhann[DWIN];

static void update_percussive(void) {
  static float rise[HP_K];
  int k, t, i;
  float tmp[2 * HP_F + 1 > HP_T ? 2 * HP_F + 1 : HP_T];
  double flux = 0, thresh;
  if (dhann[DWIN / 2] == 0)
    for (i = 0; i < DWIN; i++)
      dhann[i] = (float) (0.5 - 0.5 * cos(2.0 * M_PI * i / (DWIN - 1)));
  for (i = 0; i < DWIN; i++) {
    dre[i] = win[WIN - DWIN + i] * dhann[i];
    dim_[i] = 0;
  }
  fft_n(dre, dim_, DWIN);
  for (k = 0; k < HP_K; k++)
    hp_mag[k] = (float) log(1.0 + sqrt((double) dre[k] * dre[k] +
                                       (double) dim_[k] * dim_[k]));
  for (k = 0; k < HP_K; k++) hp_hist[hp_head][k] = hp_mag[k];
  hp_head = (hp_head + 1) % HP_T;
  for (k = 1; k < HP_K; k++) {
    float p, h, mask, sp;
    int n = 0;
    for (i = k - HP_F; i <= k + HP_F; i++)
      if (i >= 0 && i < HP_K) tmp[n++] = hp_mag[i];
    p = median(tmp, n);
    for (t = 0; t < HP_T; t++) tmp[t] = hp_hist[t][k];
    h = median(tmp, HP_T);
    mask = p * p / (p * p + h * h + 1e-9f);
    sp = hp_mag[k] * mask;
    rise[k] = sp > hp_prev[k] ? sp - hp_prev[k] : 0;
    flux += rise[k];
    hp_prev[k] = sp;
  }
  perc_odf = flux;
  if (!resting()) voices_drums(hp_mag, rise, HP_K, (double) rate / DWIN, (double) HOP / rate);
  /* a drum hit: well above the recent average, at most every ~90 ms */
  thresh = 1.6 * odf_mean + 1.0;
  hops_since_onset++;
  if (flux > thresh && hops_since_onset * HOP > 0.09 * rate) {
    an.onset = 1;
    perc_onsets++;
    hops_since_onset = 0;
  }
  odf_mean += (flux - odf_mean) * coef(1.0);
#ifdef HAVE_BTRACK
  /* BTrack keeps predicting beats through silence: no beats while resting */
  if (btrack_feed(flux) && !resting()) {
    an.beat = 1;
    btrack_beats++;
  }
  {
    /* BTrack assumes 44.1 kHz */
    double bpm = btrack_tempo() * rate / 44100.0;
    if (bpm >= 50 && bpm <= 200 && !resting()) {
      btrack_bpm_v = bpm;
      an.tempo = clamp01((bpm - 60.0) / 120.0);
    }
  }
#endif
}

double analysis_btrack_bpm(void) { return btrack_bpm_v; }

/* bass (40-150 Hz), mid (150 Hz-2 kHz), high (2-11 kHz), each as its
   energy now over its average of the last ~4 s (scaled so
   0.5 is usual), and the same eased 0.05 s
   rising and 0.3 s falling.  bass_hit: bass at least 1.8 x its usual, on
   the rise, one per 0.25 s, ready again below 1.2 x.  nothing while
   resting. */
static double band_hist[3];
static long band_n = 0;              /* hops averaged so far */
static double att_v[3];
static int hit_armed = 1;
static long hops_since_hit = 1000;
/* bass_accent: a hit well above the last one that stood out.  that one
   fades from memory, so among kicks all alike one counts now and then */
#define ACCENT_ABOVE 2.0             /* 3 dB */
#define ACCENT_FADE 10.0             /* s: alike, one in about 7 s */
static double accent_ref = 0;
static int accent_on = 0;            /* hops left to follow its peak */
static int hit_on = 0;               /* hops left in which a hit may grow */
static int was_resting = 0;
static int band_warm = 0;            /* hops left while the window fills */
static void update_bands_rel(void) {
  static const double edge[4] = { 40, 150, 2000, 11000 };
  double *out[3], *att[3];
  double k_hist = coef(4.0);
  int b, k, warming;
  out[0] = &an.bass_rel; out[1] = &an.mid_rel; out[2] = &an.high_rel;
  att[0] = &an.bass_att; att[1] = &an.mid_att; att[2] = &an.high_att;
  /* a plain average until 4 s have gone by, so a start isn't a surprise */
  if (1.0 / (band_n + 1) > k_hist) k_hist = 1.0 / (band_n + 1);
  hops_since_hit++;
  /* music back after silence: start over as at the very start, and wait
     for the window to fill with it before measuring */
  if (was_resting && !resting()) {
    band_warm = WIN / HOP;
    band_n = 0;
    hit_armed = 1;
    accent_ref = 0; accent_on = hit_on = 0;
    for (b = 0; b < 3; b++) { band_hist[b] = 0; att_v[b] = 0.5; }
  }
  was_resting = resting();
  warming = band_warm > 0;
  if (warming) {
    band_warm--;
    for (b = 0; b < 3; b++) { *out[b] = 0.5; *att[b] = att_v[b] = 0.5; }
  } else
    band_n++;
  for (b = 0; b < 3 && !warming; b++) {
    int k0 = (int) (edge[b] * WIN / rate), k1 = (int) (edge[b + 1] * WIN / rate);
    double e = 0, ratio = 0;
    if (k0 < 1) k0 = 1;
    if (k1 > WIN / 2) k1 = WIN / 2;
    for (k = k0; k < k1; k++) e += (double) fre[k] * fre[k] + (double) fim[k] * fim[k];
    e /= (k1 - k0);
    if (band_hist[b] <= 0) band_hist[b] = e;   /* first sound: usual */
    if (band_hist[b] > 1e-9) ratio = e / band_hist[b];
    *out[b] = clamp01(0.5 * ratio);
    band_hist[b] += (e - band_hist[b]) * k_hist;
    att_v[b] += (*out[b] - att_v[b]) * coef(*out[b] > att_v[b] ? 0.05 : 0.3);
    *att[b] = clamp01(att_v[b]);
    if (b == 0) {
      if (ratio < 1.2) hit_armed = 1;
      if (hit_armed && ratio >= 1.8 && hops_since_hit * HOP >= 0.25 * rate
          && !resting()) {
        an.bass_hit = 1;
        hit_armed = 0;
        hops_since_hit = 0;
        hit_on = (int) (0.12 * rate / HOP);
      }
      accent_ref *= 1 - coef(ACCENT_FADE);
      if (hit_on > 0 && accent_on <= 0 && e > accent_ref) {
        an.bass_accent = 1;
        accent_on = (int) (0.25 * rate / HOP);
        hit_on = 0;
      }
      if (hit_on > 0) hit_on--;
      if (accent_on > 0) {
        accent_on--;
        if (ACCENT_ABOVE * e > accent_ref) accent_ref = ACCENT_ABOVE * e;
      }
    }
  }
  if (resting()) {
    for (b = 0; b < 3; b++) { *out[b] = 0; *att[b] = 0; att_v[b] = 0; }
    an.bass_hit = an.bass_accent = 0;
  }
}

/* jump: the level over the last 1 s against the average power of the 6 s
   before it.  6 dB over fires; below 3 dB it is ready again.  music
   starting after silence is a jump too */
#define JMAX 1400                    /* ring size: enough up to 96 kHz */
static double jpow[JMAX];
static int jf = 86, js = 517;        /* hops in 1 s, and in the 6 s before */
static int jrate = 0;                /* the rate they were sized for */
static int jhead = 0;
static double jfast = 0, jslow = 0;
static int jump_armed = 1;
static void jump_reset(void) {
  memset(jpow, 0, sizeof(jpow));
  jrate = 0;                         /* sized again on the next hop */
  jhead = 0;
  jfast = jslow = 0;
  jump_armed = 1;
}

static void update_jump(double power) {
  double d, f, s, leave_f;
  int n;
  if (jrate != rate) {
    jrate = rate;
    jf = (int) (1.0 * rate / HOP + 0.5);
    js = (int) (6.0 * rate / HOP + 0.5);
    if (jf < 1) jf = 1;
    if (jf > JMAX / 7) jf = JMAX / 7;
    if (js < 1) js = 1;
    if (js > JMAX - jf) js = JMAX - jf;
  }
  n = jf + js;
  leave_f = jpow[(jhead + n - jf) % n];  /* fast -> slow */
  jfast += power - leave_f;
  jslow += leave_f - jpow[jhead];                /* oldest drops out */
  jpow[jhead] = power;
  jhead = (jhead + 1) % n;
  if (jfast < 0) jfast = 0;
  if (jslow < 0) jslow = 0;
  f = jfast / jf;
  s = jslow / js;
  d = 10.0 * log10((f + 1e-12) / (s + 1e-12));
  if (d < 3.0) jump_armed = 1;
  if (jump_armed && d >= 6.0 && f > 1e-6 && !resting()) {
    an.jump = 1;
    jump_armed = 0;
  }
}

static void percussive_reset(void) {
  memset(band_hist, 0, sizeof(band_hist));
  memset(att_v, 0, sizeof(att_v));
  band_n = 0;
  was_resting = 0;
  band_warm = WIN / HOP;
  hit_armed = 1;
  accent_ref = 0; accent_on = hit_on = 0;
  hops_since_hit = 1000;
  jump_reset();
  voices_reset();
  memset(hp_hist, 0, sizeof(hp_hist));
  memset(hp_prev, 0, sizeof(hp_prev));
  hp_head = 0;
  perc_odf = odf_mean = 0;
  hops_since_onset = 1000;
  btrack_bpm_v = 0;
}

/* spectral centroid, log-scaled: 200 Hz -> 0, 8 kHz -> 1 */
static void update_brightness(void) {
  int i, k0, k1;
  double sw = 0, s = 0, c, b;
  for (i = 0; i < WIN; i++) { fre[i] = win[i] * hann[i]; fim[i] = 0; }
  fft(fre, fim);
  update_percussive();
  update_bands_rel();
  voices_tune(fre, fim, WIN / 2, (double) rate / WIN, resting(), (double) HOP / rate);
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

/* after half a second below -60 dBFS the music has stopped: the views
   settle to a flat, neutral version of themselves (intensity already falls,
   density empties over its window) instead of holding the last values */
static int resting(void) { return silent_hops * HOP > 0.5 * rate; }
int analysis_resting(void) { return resting(); }

static void rest(void) {
  an.brightness += (0.5 - an.brightness) * coef(0.8);
  an.tempo *= 1.0 - coef(0.8);
}

/* beatless: few kicks and hi-hats over the last several seconds (a soft
   piano makes under one a second by mistake, drums two or more).  BTrack
   can't tell: it finds a beat in anything.  swell: how far the loudness has
   just risen, whatever it was, so soft notes count as much as loud ones */
#define DRUMS_FEW 0.8                /* a second: no beat ... */
#define DRUMS_MANY 1.6               /* ... and surely one */
static double drums = 2 * DRUMS_MANY;    /* kicks and hats a second, lately */
static double sw_fast = 0, sw_slow = 0, sw_to = 0;
static long hops_since_touch = 1000;
static void beatless_reset(void) {
  drums = 2 * DRUMS_MANY;
  sw_fast = sw_slow = sw_to = 0;
  hops_since_touch = 1000;
}

static void update_beatless(double power) {
  static int counted = 0;
  double few, up;
  int hits = voices_get()->hits - counted;
  counted += hits;
  if (hits < 0) hits = 0;                /* it was reset */
  drums += (hits * (double) rate / HOP - drums) * coef(6.0);
  /* the gaps between soft notes aren't the end of the music */
  few = silent_hops * HOP > 3.0 * rate ? 0 : clamp01((DRUMS_MANY - drums) / (DRUMS_MANY - DRUMS_FEW));
  an.beatless += (few - an.beatless) * coef(few > an.beatless ? 2.0 : 0.7);
  if (few <= 0 && an.beatless < 0.01) an.beatless = 0;
  sw_fast += (power - sw_fast) * coef(0.02);
  sw_slow += (power - sw_slow) * coef(0.5);
  up = resting() ? 0 : clamp01((10 * log10((sw_fast + 1e-12) / (sw_slow + 1e-12)) - 0.5) / 4);
  hops_since_touch++;
  if (up > 0.3 && sw_to < 0.7 * up && hops_since_touch * HOP > 0.15 * rate) {
    an.touch = 1;
    hops_since_touch = 0;
  }
  /* a breath, not a jolt: it takes half a second to come up */
  sw_to *= 1 - coef(0.6);
  if (up > sw_to) sw_to = up;
  an.swell += (sw_to - an.swell) * coef(sw_to > an.swell ? 0.25 : 0.45);
}

static void hop(void) {
  int i;
  double s2 = 0;
  const float *h = win + WIN - HOP;
  for (i = 0; i < HOP; i++) s2 += (double) h[i] * h[i];
  an.level = clamp01(sqrt(s2 / HOP));
  if (20.0 * log10(sqrt(s2 / HOP) + 1e-9) < -60.0) silent_hops++;
  else silent_hops = 0;
  update_intensity(sqrt(s2 / HOP));
  update_brightness();
  update_jump(s2 / HOP);
  update_beatless(s2 / HOP);
  if (resting()) rest();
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

/* a beat from outside: a tap, or bomb's kick detector when there's no aubio */
void analysis_note_beat(void) { an.beat = 1; }

void analysis_set_sensitivity(int s) {
  sens = s < -5 ? -5 : s > 5 ? 5 : s;
}

const analysis_t *analysis_get(void) { return &an; }

void analysis_clear_events(void) {
  an.n_notes = 0;
  an.onset = an.beat = an.section = 0;
  an.bass_hit = an.bass_accent = an.jump = an.touch = 0;
  voices_clear_events();
}

int analysis_has_aubio(void) {
#ifdef HAVE_AUBIO
  return 1;
#else
  return 0;
#endif
}

int analysis_has_tracker(void) {
#ifdef HAVE_BTRACK
  return 1;
#else
  return analysis_has_aubio();
#endif
}

/* ---- aubio: notes, onsets, pitch, density, sections ------------------ */

#ifdef HAVE_AUBIO
#include <aubio/aubio.h>

static aubio_notes_t *notes_o;
static aubio_onset_t *onset_o;
static aubio_pitch_t *pitch_o;
static aubio_tempo_t *tempo_o;
static fvec_t *in_v, *notes_v, *onset_v, *pitch_v, *tempo_v;
static double aubio_bpm = 0;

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
  tempo_v = new_fvec(2);
  tempo_o = new_aubio_tempo("default", WIN, HOP, rate);
  aubio_bpm = 0;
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
  if (tempo_o) del_aubio_tempo(tempo_o);
  if (tempo_v) del_fvec(tempo_v);
  if (in_v) del_fvec(in_v);
  if (notes_v) del_fvec(notes_v);
  if (onset_v) del_fvec(onset_v);
  if (pitch_v) del_fvec(pitch_v);
  notes_o = 0; onset_o = 0; pitch_o = 0; tempo_o = 0; tempo_v = 0;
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
    /* all attacks, keys and horns too: how busy the playing is.  the
       onset events come from the drums only (update_percussive) */
    if (onset_v->data[0] != 0) onset = 1;
  }
  update_density(onset);
  if (tempo_o) {
    /* aubio's beat tracker follows syncopated drums (breakbeats, swing)
       that timing kick drums alone gets wrong */
    aubio_tempo_do(tempo_o, in_v, tempo_v);
    /* its beats land on the tracked grid: one per beat, on time */
    if (tempo_v->data[0] != 0 && aubio_tempo_get_confidence(tempo_o) > 0.05
        && !resting()) {
      aubio_beats++;
#ifndef HAVE_BTRACK
      an.beat = 1;                  /* BTrack's beats win when it's here */
#endif
    }
    if (aubio_tempo_get_confidence(tempo_o) > 0.1) {
      double bpm = aubio_tempo_get_bpm(tempo_o);
      if (bpm >= 50 && bpm <= 200 && !resting()) {
        aubio_bpm = bpm;
#ifndef HAVE_BTRACK
        an.tempo = clamp01((bpm - 60.0) / 120.0);
#endif
      }
    }
  }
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

double analysis_bpm(void) {
#ifdef HAVE_AUBIO
  return aubio_bpm;
#else
  return 0;
#endif
}

void analysis_set_tempo(double bpm) {
  /* unknown keeps the last value: the beat tracker drops out in breaks.
     in silence the tempo rests at zero */
  if (bpm > 0 && !resting()) an.tempo = clamp01((bpm - 60.0) / 120.0);
}

/* the spectrum of the newest window in n log-spaced bands from 40 Hz to
   11 kHz, in dB */
void analysis_spectrum_db(float *out, int n) {
  int b, k;
  for (b = 0; b < n; b++) {
    double f0 = 40.0 * pow(11000.0 / 40.0, (double) b / n);
    double f1 = 40.0 * pow(11000.0 / 40.0, (double) (b + 1) / n);
    int k0 = (int) (f0 * WIN / rate), k1 = (int) (f1 * WIN / rate);
    double e = 0;
    if (k1 <= k0) k1 = k0 + 1;
    if (k1 > WIN / 2) k1 = WIN / 2;
    for (k = k0; k < k1; k++)
      e += (double) fre[k] * fre[k] + (double) fim[k] * fim[k];
    out[b] = (float) (10.0 * log10(e / (k1 - k0) + 1e-9));
  }
}

/* the same, each 0..1 on a fixed log scale (for drawing the sound) */
void analysis_spectrum(float *out, int n) {
  int b;
  analysis_spectrum_db(out, n);
  for (b = 0; b < n; b++) {
    double v = (out[b] - 20.0) / 60.0;   /* ~20..80 dB -> 0..1 */
    out[b] = (float) (v < 0 ? 0 : v > 1 ? 1 : v);
  }
}

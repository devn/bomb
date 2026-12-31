/* see voices.h */
#include <math.h>
#include <string.h>
#include "voices.h"

static voices_t vo;

/* ---- drums --------------------------------------------------------------
   the kick: the lows jump in loudness within a few hops, which a bass note
   that is held does not.  the hi-hat: the drums-only spectrum rises in the
   highs, against its own recent average and strongest */
#define JUMP 6.0              /* dB */
#define NEAR 9.0              /* dB below the recent loudest */
#define RISE 0.6              /* of the drums, over a few hops */
#define BACK 4                 /* hops: about 45 ms */
static double low_db[BACK], low_top, low_since, low_rise;
static double hat_mean, hat_top, hat_since;

void voices_drums(const float *mag, const float *rise, int n, double hz, double dt) {
  double e = 0, hi = 0, drum = 0, db, least;
  int k, nh = 0;
  for (k = 1; k < n && k * hz < 140; k++) {
    double m = exp(mag[k]) - 1;
    e += m * m;
  }
  db = 10 * log10(e + 1e-3);
  least = low_db[0];
  for (k = 1; k < BACK; k++) if (low_db[k] < least) least = low_db[k];
  low_since += dt;
  low_top -= 2.0 * dt;                       /* dB */
  if (db > low_top) low_top = db;
  for (k = 1; k < n && k * hz < 140; k++) drum += rise[k];
  low_rise = 0.6 * low_rise + drum / 3;      /* over a few hops */
  if (db > least + JUMP && db > low_top - NEAR && low_rise > RISE && low_since > 0.13) {
    double v = 1 - (low_top - db) / (NEAR + 4);
    if (v > vo.kick) vo.kick = v;
    vo.hits++;
    low_since = 0;
  }
  memmove(low_db, low_db + 1, (BACK - 1) * sizeof low_db[0]);
  low_db[BACK - 1] = db;

  for (k = (int) (6000 / hz); k < n; k++) { hi += rise[k]; nh++; }
  if (nh) hi /= nh;
  hat_since += dt;
  hat_top *= exp(-dt / 6.0);
  if (hi > 0.02 && hi > 2.2 * hat_mean && hi > 0.35 * hat_top && hat_since > 0.07) {
    if (hi > hat_top) hat_top = hi;
    if (hi / hat_top > vo.hat) vo.hat = hi / hat_top;
    hat_since = 0;
    vo.hits++;
  }
  hat_mean += (hi - hat_mean) * (1 - exp(-dt / 1.0));
}

/* ---- the tune -------------------------------------------------------------
   the peaks of the spectrum vote for the note whose overtones they would be;
   the one most agreed on is the tune, with a liking for staying near where
   it just was.  its exact pitch comes from the peaks themselves, so slides
   and vibrato show */
#define LOW 52.0               /* E3 .. E6: below is the bass line's */
#define STEPS 145              /* quarters of a semitone */
#define NPEAK 40
#define NHARM 6
#define SHARE 0.2             /* of the sound, for a note; hiss gives about 0.15 */
static double tn_top = 0, tn_level = 0, tn_gone = 1, tn_note = 0;
static double tn_cand = -100, tn_share = 0;

static double note_of(double hz) { return 69 + 12 * log(hz / 440) / log(2); }

void voices_tune(const float *re, const float *im, int n, double hz, int quiet, double dt) {
  double pf[NPEAK], pm[NPEAK], best = 0, sum = 0, note = 0, level = 0, total = 0, share = 0;
  int np = 0, i, h, k, k1 = (int) (5200 / hz), at = -1;
  double p0, p1, p2;
  double sal[STEPS];
  if (k1 > n - 2) k1 = n - 2;
#define P(k) ((double) re[k] * re[k] + (double) im[k] * im[k])
  p0 = P(5); p1 = P(6);
  for (k = 6; k < k1; k++, p0 = p1, p1 = p2) {
    p2 = P(k + 1);
    total += p1;
    if (p1 > p0 && p1 >= p2 && p1 > 1e-4) {
      double a = log(p0 + 1e-12), b = log(p1), c = log(p2 + 1e-12);
      double d = 0.5 * (a - c) / (a - 2 * b + c), m = sqrt(p1);
      int j = np;
      if (np == NPEAK) {                    /* the weakest makes room */
        for (j = 0, i = 1; i < np; i++) if (pm[i] < pm[j]) j = i;
        if (pm[j] >= m) continue;
      } else
        np++;
      pf[j] = note_of((k + d) * hz);
      pm[j] = m;
    }
  }
#undef P
  memset(sal, 0, sizeof sal);
  for (i = 0; i < np; i++) {
    double m = pow(pm[i], 0.6);             /* loud ones don't drown the rest */
    for (h = 1; h <= NHARM; h++) {
      double f = pf[i] - 12 * log(h) / log(2), s = (f - LOW) * 4;
      int s0 = (int) floor(s) - 1, j;
      for (j = s0; j <= s0 + 3; j++) {
        double w = 1 - fabs(j - s) / 2;
        if (j >= 0 && j < STEPS && w > 0) sal[j] += w * m * pow(0.78, h - 1);
      }
    }
  }
  for (i = 0; i < STEPS; i++) {
    double v = sal[i], d = LOW + i / 4.0 - tn_note;
    sum += v;
    if (vo.on || tn_gone < 0.15) v *= 1 + 0.35 * exp(-d * d / 8);
    if (v > best) { best = v; at = i; }
  }
  sum /= STEPS;
  if (at >= 0) {
    /* the exact pitch, from the overtones that voted for it */
    double w = 0, x = 0, q = LOW + at / 4.0;
    for (i = 0; i < np; i++)
      for (h = 1; h <= NHARM; h++) {
        double f = pf[i] - 12 * log(h) / log(2);
        if (fabs(f - q) < 0.6) { x += f * pm[i] * sqrt(h); w += pm[i] * sqrt(h); level += pm[i]; share += pm[i] * pm[i]; }
      }
    note = w > 0 ? x / w : q;
  }
  /* how much of the sound that note and its overtones are.  a peak's power
     is spread over about one and a half bins (the window's shape) */
  share = total > 0 ? 1.5 * share / total : 0;
  tn_share += (share - tn_share) * (1 - exp(-dt / 0.05));
  tn_top *= exp(-dt / 8.0);
  if (level > tn_top) tn_top = level;
  /* it is there when one note stands well out of the rest, not when a noise
     or a thick chord spreads the votes */
  if (!quiet && at >= 0 && best > 3.0 * sum && tn_share > (vo.on ? SHARE * 0.75 : SHARE) && level > 0.12 * tn_top && level > 0.5) {
    double jump = fabs(note - tn_note);
    if (vo.on && jump > 1.5) {
      /* a leap must last two hops, so a stray one doesn't tear the line */
      if (fabs(note - tn_cand) < 1 ) { tn_note = note; vo.strokes++; }
      tn_cand = note;
    } else if (!vo.on) {
      if (fabs(note - tn_cand) < 1) {
        if (tn_gone > 0.12 || jump > 1.5) vo.strokes++;
        vo.on = 1;
        tn_note = note;
      }
      tn_cand = note;
    } else {
      tn_note += (note - tn_note) * (1 - exp(-dt / 0.02));
      tn_cand = note;
    }
    tn_gone = 0;
    tn_level += (level / tn_top - tn_level) * (1 - exp(-dt / 0.03));
  } else {
    tn_gone += dt;
    if (tn_gone > 0.06 || quiet) { vo.on = 0; tn_level = 0; }
  }
  vo.note = tn_note;
  vo.level = tn_level;
}

const voices_t *voices_get(void) { return &vo; }
void voices_clear_events(void) { vo.kick = vo.hat = 0; }

void voices_reset(void) {
  memset(&vo, 0, sizeof vo);
  memset(low_db, 0, sizeof low_db);
  low_top = low_since = low_rise = hat_mean = hat_top = hat_since = 0;
  tn_top = tn_level = tn_note = 0;
  tn_cand = -100;
  tn_share = 0;
  tn_gone = 1;
}

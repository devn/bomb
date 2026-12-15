/* cut.c: decisions for the cut rotation (see cut.h) */
#include <math.h>
#include <string.h>
#include "cut.h"

int cut_phrases_ready = 0;

#define ENTER_LEVEL 0.7
#define LEAVE_LEVEL 0.5
#define HOLD_BEATS 4
#define HOLD_SECS 2.0           /* stands in for 4 beats when none arrive */
#define BURST_MIN 8             /* a rotation lasts 8-16 beats ... */
#define BURST_MAX 16
#define BURST_SECS_PER_BEAT 1.0 /* ... or that many seconds without beats */
#define MIN_GAP (1.0 / 3.0 - 1e-6)    /* at most 3 cuts a second */
#define NOTE_MIN 0.6
#define NOTE_DEV_K 0.5          /* strong: this many spreads above the mean */
#define NOTE_DEV_MIN 0.06       /* so a steady stream doesn't fire on noise */
#define NOTE_MEAN_SECS 2.0
#define NOTE_FALLBACK_BEATS 4   /* no strong note this long: cut on a beat */

void cut_reset(cut_state_t *s, int (*rnd)(void)) {
  memset(s, 0, sizeof *s);
  s->kind = (rnd() & 0x100) ? CUT_STRETCH : CUT_LIFT;
  s->since = -1;
  s->low_since = -1;
  s->last_beat_t = -1e9;
  s->last_note_t = -1e9;
}

int cut_update(cut_state_t *s, double t, double lift, double stretch,
               int beat, int silent, int (*rnd)(void)) {
  double m = s->kind == CUT_LIFT ? lift : stretch;
  int no_beat;

  if (beat) s->last_beat_t = t;
  no_beat = t - s->last_beat_t >= HOLD_SECS;

  if (!s->active) {
    if (t < s->cool_until) {   /* after a rotation, the picture stays */
      s->since = -1;
      s->beats_held = 0;
      return CUT_NONE;
    }
    if (m >= ENTER_LEVEL) {
      if (s->since < 0) s->since = t;
    } else {
      s->since = -1;
    }
    if (beat) s->beats_held = m >= ENTER_LEVEL ? s->beats_held + 1 : 0;
    if (s->beats_held >= HOLD_BEATS ||
        (no_beat && s->since >= 0 && t - s->since >= HOLD_SECS)) {
      int n = cut_phrases_ready ? 4 : 3;
      s->active = 1;
      s->cue = (rnd() & 0xffff) % n;
      s->burst = BURST_MIN + ((rnd() >> 12) & 0xff) % (BURST_MAX - BURST_MIN + 1);
      s->beats_held = s->beats_low = s->beats_in = s->beat_no = 0;
      s->since = t;
      s->low_since = -1;
      s->last_cut = t;
      s->recent_vel = s->recent_dev = 0;
      s->notes_seen = 0;
      s->beats_no_cut = 0;
      s->last_note_t = -1e9;
      s->last_slot = 0;       /* slot 0 is the view on screen */
      return CUT_ENTER;
    }
    return CUT_NONE;
  }

  if (beat) s->beats_in++;
  if (m < LEAVE_LEVEL) {
    if (s->low_since < 0) s->low_since = t;
  } else {
    s->low_since = -1;
  }
  if (beat) s->beats_low = m < LEAVE_LEVEL ? s->beats_low + 1 : 0;

  if (silent || s->beats_low >= HOLD_BEATS ||
      (no_beat && s->low_since >= 0 && t - s->low_since >= HOLD_SECS) ||
      s->beats_in >= s->burst ||
      t - s->since >= s->burst * BURST_SECS_PER_BEAT) {
    s->active = 0;
    s->cool_until = t + CUT_COOL_SECS;
    s->kind = (rnd() & 0x100) ? CUT_STRETCH : CUT_LIFT;
    s->beats_held = 0;
    s->since = -1;
    return CUT_LEAVE;
  }
  return CUT_NONE;
}

int cut_due(cut_state_t *s, double t, int beat, double note_vel, int phrase_slot) {
  int want = 0;

  if (!s->active) return 0;
  if (beat) s->beat_no++;
  if (beat) s->beats_no_cut++;
  switch (s->cue) {
  case CUE_BEAT: want = beat; break;
  case CUE_BEAT2: want = beat && (s->beat_no & 1) == 0; break;
  case CUE_PHRASE: want = phrase_slot >= 0; break;
  case CUE_NOTE:
    if (note_vel > 0) {
      /* against the recent notes' mean and spread: aubio's velocities
         are compressed (most notes 0.8-0.9), so a ratio can't work */
      double dt = t - s->last_note_t;
      double a = dt > 1e6 ? 1 : 1 - exp(-dt / NOTE_MEAN_SECS);
      /* the first few: a plain average, so one odd note doesn't set it */
      if (++s->notes_seen > 1 && a < 1.0 / s->notes_seen) a = 1.0 / s->notes_seen;
      double dev = s->recent_dev < NOTE_DEV_MIN ? NOTE_DEV_MIN : s->recent_dev;
      double bar = s->recent_vel + NOTE_DEV_K * dev;
      if (bar < NOTE_MIN) bar = NOTE_MIN;
      want = note_vel >= bar;
      if (dt > 1e6) {
        s->recent_vel = note_vel;
        s->recent_dev = 0;
      } else {
        s->recent_dev += a * (fabs(note_vel - s->recent_vel) - s->recent_dev);
        s->recent_vel += a * (note_vel - s->recent_vel);
      }
      s->last_note_t = t;
    }
    /* aubio hears only a note or two a second in busy music: if none
       stands out for a while, the beat keeps the cuts coming */
    if (beat && s->beats_no_cut > NOTE_FALLBACK_BEATS) want = 1;
    break;
  }
  if (!want || t - s->last_cut < MIN_GAP) return 0;
  s->last_cut = t;
  s->beats_no_cut = 0;
  return 1;
}

int cut_pick(cut_state_t *s, int n, int phrase_slot, int (*rnd)(void)) {
  int pick;

  s->n_slots = n;
  if (n < 2) return s->last_slot = 0;
  if (s->last_slot < 0 || s->last_slot >= n) s->last_slot = 0;
  if (phrase_slot >= 0 && phrase_slot < n && phrase_slot != s->last_slot) {
    pick = phrase_slot;
  } else {
    pick = (rnd() & 0xffff) % (n - 1);
    if (pick >= s->last_slot) pick++;
  }
  return s->last_slot = pick;
}

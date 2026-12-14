/* cut.c: decisions for the cut rotation (see cut.h) */
#include <math.h>
#include <string.h>
#include "cut.h"

int cut_phrases_ready = 0;

#define ENTER_LEVEL 0.7
#define LEAVE_LEVEL 0.5
#define HOLD_BEATS 4
#define HOLD_SECS 2.0           /* stands in for 4 beats when none arrive */
#define LIFT_MAX_BEATS 16
#define MIN_GAP (1.0 / 3.0 - 1e-6)    /* at most 3 cuts a second */
#define NOTE_MIN 0.6
#define NOTE_RATIO 1.5
#define NOTE_MEAN_SECS 2.0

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
      s->beats_held = s->beats_low = s->beats_in = s->beat_no = 0;
      s->since = t;
      s->low_since = -1;
      s->last_cut = t;
      s->recent_vel = 0;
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
      (s->kind == CUT_LIFT && s->beats_in >= LIFT_MAX_BEATS)) {
    s->active = 0;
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
  switch (s->cue) {
  case CUE_BEAT: want = beat; break;
  case CUE_BEAT2: want = beat && (s->beat_no & 1) == 0; break;
  case CUE_PHRASE: want = phrase_slot >= 0; break;
  case CUE_NOTE:
    if (note_vel > 0) {
      double bar = NOTE_RATIO * s->recent_vel;
      double dt = t - s->last_note_t;
      double a = dt > 1e6 ? 1 : 1 - exp(-dt / NOTE_MEAN_SECS);
      if (bar < NOTE_MIN) bar = NOTE_MIN;
      want = note_vel >= bar;
      if (dt > 1e6) s->recent_vel = note_vel;
      else s->recent_vel += a * (note_vel - s->recent_vel);
      s->last_note_t = t;
    }
    break;
  }
  if (!want || t - s->last_cut < MIN_GAP) return 0;
  s->last_cut = t;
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

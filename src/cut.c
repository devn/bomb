/* cut.c: decisions for the cut rotation (see cut.h) */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cut.h"

int cut_phrases_ready = 0;
int cut_enter_one_in = 3, cut_enabled = 1;
const char *cut_kind_names[2] = { "lift", "stretch" };
const char *cut_cue_names[4] = { "beat", "beat2", "note", "phrase" };

#define ENTER_LEVEL 0.7         /* the bars until the song is known */
#define LEAVE_LEVEL 0.5
#define SONG_MIN 20             /* seconds before the song's own bars */
#define SONG_TOP 0.85           /* enter at the song's top 15% ... */
#define ENTER_MIN 0.5           /* ... but never below this (more when calm, */
#define ENTER_MIN_CALM 0.2      /* up to 0.7), and never */
#define ENTER_MAX ENTER_LEVEL   /* above the fixed bar: peaks only lower it */
#define LEAVE_BELOW 0.15        /* leave this far below the enter bar */
#define LEAVE_MIN 0.4
#define BAR_EPS 1e-9            /* a steady measure sits on its own bar */
#define DOUBLE_BPM 110          /* faster than this and sparser than this */
#define DOUBLE_DENS 0.45        /* reads as a double-time: half the tempo */
#define CALM_GAP 1.0            /* calm music: this much more between cuts */
#define SETTLE_SECS 1.5         /* a melt over, the new view plays this long */
#define SETTLE_CALM 2.5         /* (and this much more in calm music) */
#define ROT_MIN_SECS 20         /* a rotation ends 20-40 s after it began */
#define ROT_MAX_SECS 40
#define HOLD_BEATS 4
#define HOLD_SECS 2.0           /* stands in for 4 beats when none arrive */
#define REFRESH_MIN 16          /* fresh views and cue every 16-32 beats */
#define REFRESH_MAX 32
#define HOLD_MIN 4              /* sometimes a refresh first holds the view */
#define HOLD_MAX 8              /* on screen 4-8 beats */
#define NOBEAT_SECS 0.5         /* without beats, a beat's worth of time */
#define MIN_GAP (1.0 / 3.0 - 1e-6)    /* at most 3 cuts a second */
#define NOTE_MIN 0.6
#define NOTE_DEV_K 0.5          /* strong: this many spreads above the mean */
#define NOTE_DEV_MIN 0.06       /* so a steady stream doesn't fire on noise */
#define NOTE_MEAN_SECS 2.0
#define NOTE_FALLBACK_BEATS 4   /* no strong note this long: cut on a beat */

void cut_reset(cut_state_t *s, int (*rnd)(void)) {
  cut_song_t song = s->song;
  memset(s, 0, sizeof *s);
  s->song = song;
  s->kind = (rnd() & 0x100) ? CUT_STRETCH : CUT_LIFT;
  s->since = -1;
  s->low_since = -1;
  s->last_beat_t = -1e9;
  s->last_note_t = -1e9;
}

void cut_forget(cut_state_t *s) {
  memset(&s->song, 0, sizeof s->song);
}

static int cmp_double(const void *a, const void *b) {
  double x = *(const double *) a, y = *(const double *) b;
  return x < y ? -1 : x > y;
}

static double clamp01(double x) {
  return x < 0 ? 0 : x > 1 ? 1 : x;
}

/* the bars and calm from the kept seconds */
static void song_judge(cut_song_t *g) {
  double v[CUT_HIST], bpm = 0, dens = 0, tempo_c, dens_c;
  int i, k, nb = 0, nd = 0;
  for (i = 0; i < g->n; i++) {
    if (g->bpm[i] > 0) { bpm += g->bpm[i]; nb++; }
    if (g->density[i] >= 0) { dens += g->density[i]; nd++; }
  }
  /* slow (80 bpm or less) and sparse (density 0.3 or less) are calm;
     120 bpm and 0.6 are busy; what isn't known counts half */
  tempo_c = nb ? clamp01((120 - bpm / nb) / 40) : 0.5;
  dens_c = nd ? clamp01((0.6 - dens / nd) / 0.3) : 0.5;
  g->calm = (tempo_c + dens_c) / 2;
  for (k = 0; k < 2; k++) {
    const double *h = k == CUT_LIFT ? g->lift : g->stretch;
    if (g->n < SONG_MIN) {
      g->enter[k] = ENTER_LEVEL;
      g->leave[k] = LEAVE_LEVEL;
      continue;
    }
    memcpy(v, h, g->n * sizeof v[0]);
    qsort(v, g->n, sizeof v[0], cmp_double);
    g->enter[k] = v[(int) ceil(SONG_TOP * g->n) - 1];     /* nearest rank */
    if (g->enter[k] < ENTER_MIN + ENTER_MIN_CALM * g->calm)
      g->enter[k] = ENTER_MIN + ENTER_MIN_CALM * g->calm;
    if (g->enter[k] > ENTER_MAX) g->enter[k] = ENTER_MAX;
    g->leave[k] = g->enter[k] - LEAVE_BELOW;
    if (g->leave[k] < LEAVE_MIN) g->leave[k] = LEAVE_MIN;
  }
}

void cut_feed(cut_state_t *s, double t, double lift, double stretch,
              double bpm, double density) {
  cut_song_t *g = &s->song;
  if (g->sum_n == 0 || t < g->sec_t) {   /* a new second (or clock) */
    g->sec_t = t;
    g->sum_lift = g->sum_stretch = g->sum_bpm = g->sum_density = 0;
    g->sum_n = g->bpm_n = g->density_n = 0;
  }
  g->sum_lift += lift;
  g->sum_stretch += stretch;
  g->sum_n++;
  if (bpm > DOUBLE_BPM && density >= 0 && density < DOUBLE_DENS)
    bpm /= 2;           /* aubio double-times a slow sparse song */
  if (bpm > 0) { g->sum_bpm += bpm; g->bpm_n++; }
  if (density >= 0) { g->sum_density += density; g->density_n++; }
  if (t - g->sec_t >= 1.0) {             /* keep the second's means */
    int k = g->head;
    g->lift[k] = g->sum_lift / g->sum_n;
    g->stretch[k] = g->sum_stretch / g->sum_n;
    g->bpm[k] = g->bpm_n ? g->sum_bpm / g->bpm_n : 0;
    g->density[k] = g->density_n ? g->sum_density / g->density_n : -1;
    g->head = (k + 1) % CUT_HIST;
    if (g->n < CUT_HIST) g->n++;
    g->sum_n = 0;
    song_judge(g);
  }
}

double cut_calm(const cut_state_t *s) {
  return s->song.n ? s->song.calm : 0;
}

double cut_enter_bar(const cut_state_t *s) {
  return s->song.n < SONG_MIN ? ENTER_LEVEL : s->song.enter[s->kind & 1];
}

double cut_leave_bar(const cut_state_t *s) {
  return s->song.n < SONG_MIN ? LEAVE_LEVEL : s->song.leave[s->kind & 1];
}

double cut_rest_secs(const cut_state_t *s) {
  return CUT_REST_SECS + CUT_REST_CALM * cut_calm(s);
}

int cut_holding(const cut_state_t *s) {
  return s->active && s->hold > 0;
}

double cut_gap(const cut_state_t *s) {
  return MIN_GAP + CALM_GAP * cut_calm(s);
}

/* a cue other than not (-1: any); never CUE_BEAT, a cut every beat is
   too busy */
static int pick_cue(const cut_state_t *s, int not, int (*rnd)(void)) {
  int n = cut_phrases_ready ? 4 : 3;
  int lo = CUE_BEAT2, k = n - lo, c;
  if (not >= lo && not < n && k > 1) {
    c = lo + (rnd() & 0xffff) % (k - 1);
    if (c >= not) c++;
  } else
    c = lo + (rnd() & 0xffff) % k;
  return c;
}

static void next_refresh(cut_state_t *s, double t, int (*rnd)(void)) {
  s->refresh_in = REFRESH_MIN +
                  ((rnd() >> 4) & 0xffff) % (REFRESH_MAX - REFRESH_MIN + 1);
  s->beats_refresh = 0;
  s->refresh_t = t;
}

int cut_update(cut_state_t *s, double t, double lift, double stretch,
               int beat, int silent, int (*rnd)(void)) {
  double m = s->kind == CUT_LIFT ? lift : stretch;
  double enter = cut_enter_bar(s) - BAR_EPS, leave = cut_leave_bar(s);
  int no_beat;

  if (beat) s->last_beat_t = t;
  no_beat = t - s->last_beat_t >= HOLD_SECS;

  if (!s->active) {
    if (t < s->cool_until) {   /* after a rotation, the picture stays */
      s->since = -1;
      s->beats_held = 0;
      return CUT_NONE;
    }
    if (m >= enter) {
      if (s->since < 0) s->since = t;
    } else {
      s->since = -1;
    }
    if (beat) s->beats_held = m >= enter ? s->beats_held + 1 : 0;
    if (s->beats_held >= HOLD_BEATS ||
        (no_beat && s->since >= 0 && t - s->since >= HOLD_SECS)) {
      if (cut_enter_one_in > 1 &&
          ((rnd() >> 4) & 0xffff) % cut_enter_one_in != 0) {
        s->cool_until = t + cut_rest_secs(s);     /* declined: rest */
        s->beats_held = 0;
        s->since = -1;
        return CUT_NONE;
      }
      s->active = 1;
      s->enter_t = t;
      s->max_secs = ROT_MIN_SECS +
                    ((rnd() >> 4) & 0xffff) % (ROT_MAX_SECS - ROT_MIN_SECS + 1);
      s->cue = pick_cue(s, -1, rnd);
      next_refresh(s, t, rnd);
      s->hold = 0;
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
  if (s->hold > 0 && (beat || (no_beat &&
      t - s->hold_t >= s->hold_len * NOBEAT_SECS))) {
    if (beat) s->hold--;          /* this beat may cut again */
    else s->hold = 0;
  }
  if (m < leave) {
    if (s->low_since < 0) s->low_since = t;
  } else {
    s->low_since = -1;
  }
  if (beat) s->beats_low = m < leave ? s->beats_low + 1 : 0;

  if (silent || s->beats_low >= HOLD_BEATS ||
      (s->max_secs > 0 && t - s->enter_t >= s->max_secs) ||
      (no_beat && s->low_since >= 0 && t - s->low_since >= HOLD_SECS)) {
    s->active = 0;
    s->hold = 0;
    s->cool_until = t + cut_rest_secs(s);
    s->kind = (rnd() & 0x100) ? CUT_STRETCH : CUT_LIFT;
    s->beats_held = 0;
    s->since = -1;
    return CUT_LEAVE;
  }
  /* still intense: every so often, fresh views and another cue, and
     half the time a hold on the view on screen first */
  if (beat) s->beats_refresh++;
  if (s->beats_refresh >= s->refresh_in ||
      (no_beat && t - s->refresh_t >= s->refresh_in * NOBEAT_SECS)) {
    s->cue = pick_cue(s, s->cue, rnd);
    next_refresh(s, t, rnd);
    s->beat_no = 0;
    s->beats_no_cut = 0;
    if ((rnd() >> 8) & 1) {
      s->hold = s->hold_len = HOLD_MIN +
                ((rnd() >> 4) & 0xffff) % (HOLD_MAX - HOLD_MIN + 1);
      s->hold_t = t;
    } else
      s->hold = 0;
    return CUT_REFRESH;
  }
  return CUT_NONE;
}

int cut_due(cut_state_t *s, double t, int beat, double note_vel, int phrase_slot,
            double clear_secs) {
  int want = 0;

  if (!s->active || s->hold > 0) return 0;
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
  if (!want || t - s->last_cut < cut_gap(s)) return 0;
  if (clear_secs < SETTLE_SECS + SETTLE_CALM * cut_calm(s)) return 0;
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

void cut_status(char *buf, int n, const cut_state_t *s, int rotating,
                int views, double ms, double rest_left) {
  const char *kind = cut_kind_names[s->kind & 1];
  if (ms > 99.9) ms = 99.9;             /* keep it on the line */
  if (views > 9) views = 9;
  if (rest_left > 99) rest_left = 99;
  if (!rotating && !cut_enabled)
    snprintf(buf, n, "cut: off");
  else if (rotating)
    snprintf(buf, n, "%s: %s (%s) %d views %.1fms calm %.1f",
             cut_holding(s) ? "holding" : "cutting",
             cut_cue_names[s->cue & 3], kind, views, ms, cut_calm(s));
  else if (rest_left > 0)
    snprintf(buf, n, "cut: %s armed in %.0fs, calm %.1f", kind, rest_left,
             cut_calm(s));
  else
    snprintf(buf, n, "cut: %s armed, calm %.1f", kind, cut_calm(s));
}

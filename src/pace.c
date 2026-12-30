/* pace.c: decisions for auto mode's pace in listen mode (see pace.h) */
#include "pace.h"

void pace_off(pace_state_t *s) {
  s->on = 0;
}

void pace_restart(pace_state_t *s, double t, int view, int (*rnd)(void)) {
  s->on = 1;
  s->view = view;
  s->since = t;
  s->hold = PACE_MIN_SECS +
            (PACE_MAX_SECS - PACE_MIN_SECS) * (rnd() % 1001) / 1000.0;
}

int pace_update(pace_state_t *s, double t, int view, int held, int jump,
                int (*rnd)(void)) {
  double up;
  int i, first = 0;
  for (i = 0; i < PACE_SHOWS; i++) {    /* a long overdue word goes first */
    if (s->asked[i] && t - s->wait[i] > PACE_OVERDUE) first = 1;
    s->asked[i] = 0;
  }
  if (held) {
    pace_off(s);
    return PACE_NONE;
  }
  /* something else changed the view, or the clock was set back */
  if (!s->on || view != s->view || t < s->since) {
    pace_restart(s, t, view, rnd);
    return PACE_NONE;
  }
  if (first) return PACE_NONE;
  up = t - s->since;
  if (jump && up >= PACE_MIN_SECS) return s->last = PACE_JUMP;
  if (up >= s->hold) return s->last = PACE_TIMED;
  return PACE_NONE;
}

int pace_ask(pace_state_t *s, double t, int view, int what) {
  if (!s->waiting[what] || t < s->wait[what]) s->wait[what] = t;
  s->waiting[what] = s->asked[what] = 1;
  return s->on && view == s->view && t - s->since >= PACE_MIN_SECS;
}

void pace_shown(pace_state_t *s, int what) {
  s->waiting[what] = s->asked[what] = 0;
}

int pace_pick_view(pace_recent_t *recent, int now, int nviews, int mask,
                   int favorites, int (*rnd)(void)) {
  int out = 0, all = (1 << nviews) - 1, i, v, total = 0, at;
  if (recent) {
    out = now >= 0 && now < nviews ? 1 << now : 0;
    for (i = 0; i < recent->n; i++) out |= 1 << recent->view[i];
  }
  if (!(mask & all & ~out)) out = now >= 0 && now < nviews ? 1 << now : 0;
  if (!(mask & all & ~out)) out = 0;
  if (!(mask & all)) return now;         /* none is allowed */
  mask &= all & ~out;
  for (v = 0; v < nviews; v++)
    if (mask >> v & 1) total += favorites >> v & 1 ? 2 : 1;
  at = rnd() % total;
  for (v = 0; v < nviews; v++)
    if (mask >> v & 1 && (at -= favorites >> v & 1 ? 2 : 1) < 0) break;
  if (recent) {
    if (recent->n < PACE_RECENT) recent->n++;
    for (i = recent->n - 1; i > 0; i--) recent->view[i] = recent->view[i - 1];
    recent->view[0] = v;
  }
  return v;
}

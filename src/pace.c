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
  if (held) {
    pace_off(s);
    return PACE_NONE;
  }
  if (!s->on || view != s->view) {      /* something else changed the view */
    pace_restart(s, t, view, rnd);
    return PACE_NONE;
  }
  up = t - s->since;
  if (jump && up >= PACE_MIN_SECS) return s->last = PACE_JUMP;
  if (up >= s->hold) return s->last = PACE_TIMED;
  return PACE_NONE;
}

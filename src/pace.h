/* pace.h: how long auto mode keeps a view in listen mode, and when the
   next is due.  Pure decisions, as in cut.h: no bomb globals, and
   randomness is passed in so tests are deterministic. */
#ifndef PACE_H
#define PACE_H

enum { PACE_NONE, PACE_TIMED, PACE_JUMP };      /* why a change is due */
#define PACE_MIN_SECS 20.0      /* a view stays 20-40 s; a jump in loudness */
#define PACE_MAX_SECS 40.0      /* may end it early, but not before 20 */
#define PACE_JUMP_MELT 0.6      /* a jump's melt, times the normal length */

typedef struct {
  int on;                   /* the clock runs (0: starts at the next update) */
  int view;                 /* the view it runs for */
  double since, hold;       /* when it started, and how long the view stays */
  int last;                 /* why the last change was due (for the checks) */
} pace_state_t;

/* the clock stops: auto mode went off, or something else has the view */
void pace_off(pace_state_t *s);

/* the view on screen now gets its own 20-40 s from t */
void pace_restart(pace_state_t *s, double t, int view, int (*rnd)(void));

/* each frame: PACE_TIMED or PACE_JUMP when a change is due, and again each
   frame until the caller has made it and called pace_restart.  held: the
   view belongs to something else (a rotation, a camera ...), so nothing is
   due, and the clock starts anew afterwards.  jump: the loudness jumped */
int pace_update(pace_state_t *s, double t, int view, int held, int jump,
                int (*rnd)(void));

#endif

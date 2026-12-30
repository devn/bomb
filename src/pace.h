/* pace.h: how long auto mode keeps a view in listen mode, when the next
   is due, and when auto mode's own word or camera may take its turn.  Pure decisions, as in cut.h: no bomb globals, and
   randomness is passed in so tests are deterministic. */
#ifndef PACE_H
#define PACE_H

enum { PACE_NONE, PACE_TIMED, PACE_JUMP };      /* why a change is due */
#define PACE_MIN_SECS 20.0      /* a view stays 20-40 s; a jump in loudness */
#define PACE_MAX_SECS 40.0      /* may end it early, but not before 20 */
#define PACE_OVERDUE 60.0       /* a word or camera waiting longer goes first */
#define PACE_JUMP_MELT 0.6      /* a jump's melt, times the normal length */

enum { PACE_WORD, PACE_CAMERA, PACE_SHOWS };    /* what may ask for a turn */

typedef struct {
  int on;                   /* the clock runs (0: starts at the next update) */
  int view;                 /* the view it runs for */
  double since, hold;       /* when it started, and how long the view stays */
  int last;                 /* why the last change was due (for the checks) */
  int waiting[PACE_SHOWS];  /* a word or camera is overdue ... */
  double wait[PACE_SHOWS];  /* ... since then */
  int asked[PACE_SHOWS];    /* it asked since the last update */
} pace_state_t;

/* the clock stops: auto mode went off, or something else has the view */
void pace_off(pace_state_t *s);

/* the view on screen now gets its own 20-40 s from t */
void pace_restart(pace_state_t *s, double t, int view, int (*rnd)(void));

/* each frame: PACE_TIMED or PACE_JUMP when a change is due, and again each
   frame until the caller has made it and called pace_restart.  held: the
   view belongs to something else (a rotation, a camera ...), so nothing is
   due, and the clock starts anew afterwards.  jump: the loudness jumped.
   A change gives way to a word or camera overdue for over 60 s */
int pace_update(pace_state_t *s, double t, int view, int held, int jump,
                int (*rnd)(void));

/* each frame a word or camera is due, before pace_update: may it start?
   Showing changes the view, so the one on screen must have been up 20 s,
   and nothing else may have it.  It keeps its place until pace_shown */
int pace_ask(pace_state_t *s, double t, int view, int what);
void pace_shown(pace_state_t *s, int what);     /* it started, or gave up */

/* the view for a new random look, of those in mask (bit n = view n).  The
   favorites are twice as likely as the rest, no more, and the last few
   views sit out while there are others.  recent: 0 = don't care, or remember */
#define PACE_RECENT 5
typedef struct { int n, view[PACE_RECENT]; } pace_recent_t;
int pace_pick_view(pace_recent_t *recent, int now, int nviews, int mask,
                   int favorites, int (*rnd)(void));

#endif

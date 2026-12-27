/* the warp layer's slow motion: it breathes in and out and sways from side
   to side in time with the music */
#ifndef MOTION_H
#define MOTION_H
#include "analysis.h"

typedef struct {
  double phase;      /* of the breath, 0..2 */
  double rate;       /* breaths a second, eased; 0 = not started */
  int beats;         /* in a breath */
  double sway;       /* of the sway, 0..2 */
  double back;       /* in: 0 = the sway goes forward .. 2 = backward (a flip) */
  double wide;       /* the sway's width, eased */
  double zoom, rot;  /* out: to add to warp_zoom and warp_rot */
  double depth, reach;         /* the picture's motion, eased in and out */
  double view_zoom, view_turn; /* out: the whole picture's scale (1 = as it
                                  is) and turn, in degrees clockwise */
} motion_t;

/* one frame, dt seconds.  still: 0 = full motion .. 1 = none */
void motion_step(motion_t *m, const analysis_t *a, double still, double dt);

/* after motion_step: the whole picture breathes and sways too.  how far:
   0 (it comes to rest, as it is) .. 1, eased over a second or so.  the scale always hides the corners
   that the turn would bare */
void motion_view(motion_t *m, const analysis_t *a, double how_far, double dt);

/* auto mode: motion comes for 20-45 s and goes for 25-60, longer and sooner
   in calm music (calm 0..1).  it changes at a musical moment: strong (a new
   section, a drop) or phrase (the end of one).  returns whether it is on */
typedef struct { double t, hold; int on; } motion_auto_t;
int motion_auto(motion_auto_t *s, int on, double calm, int strong, int phrase,
                double dt, int (*rnd)(void));

/* flips: a big bass hit turns one thing round: the sway, the palette's
   cycling, or the way the pattern and its trails travel.  way: 1 = as
   usual, -1 = reversed; it glides from one to the other, a little too far
   at first, so the hit is answered */
enum { FLIP_SWAY, FLIP_COLOR, FLIP_TRAVEL, FLIP_N };
typedef struct {
  double way[FLIP_N];        /* out */
  int dir[FLIP_N];           /* 1 or -1; 0 = not started */
  double kick[FLIP_N];
  double wait;               /* s until the next may come */
  int last;                  /* 1 + the last one flipped */
} flips_t;
/* one frame.  can: how much each shows now, 0 = not at all; calm 0..1
   keeps them further apart.  returns the one flipped, or -1 */
int flips_step(flips_t *f, int hit, double calm, const double can[FLIP_N],
               double dt, int (*rnd)(void));

#endif

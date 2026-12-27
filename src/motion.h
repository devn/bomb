/* the warp layer's slow motion: it breathes in and out and sways from side
   to side in time with the music */
#ifndef MOTION_H
#define MOTION_H
#include "analysis.h"

typedef struct {
  double phase;      /* of the breath, 0..2 (the sway takes two breaths) */
  double rate;       /* breaths a second, eased; 0 = not started */
  int beats;         /* in a breath */
  double wide;       /* the sway's width, eased */
  double zoom, rot;  /* out: to add to warp_zoom and warp_rot */
} motion_t;

/* one frame, dt seconds.  still: 0 = full motion .. 1 = none */
void motion_step(motion_t *m, const analysis_t *a, double still, double dt);

#endif

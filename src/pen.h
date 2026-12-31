/* pen.h: the live sound as a moving curve (ring, spiral, flower, line, knot)
   drawn into a flowing field.  scenes change with the music.  ribbons.c is
   the view made of it, paint.c draws with it over the other views */
#ifndef PEN_H
#define PEN_H
#include "analysis.h"
#include "voices.h"
#include "field.h"

#define PEN_AWAY 160           /* frames without a step before it forgets */

typedef struct {
  double dries;                /* seconds */
  double fine;                 /* the line's width, 1 = usual */
  int roams;                   /* goes about the picture, or stays in the middle */
} pen_way_t;

/* every frame: what is heard, and the frame's length */
void pen_listen(const analysis_t *a, const voices_t *v, int beats, double dt);
/* one step of flow and drawing, for all that was heard since the last */
void pen_step(field_t *f, const pen_way_t *w);
/* its middle, in units (field.h) from the picture's */
void pen_spot(double *x, double *y);
int  pen_in_use(const field_t *f);       /* drawing in another field just now */
#endif

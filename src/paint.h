/* paint.h: the sound paints on any view (^D).  the pen moves the view's own
   palette colors along the ribbons it draws, so they are part of the
   picture; blooms (brush.h) open on the hits that stand out.  both are also
   pressed into the views that grow from a board, which melt them */
#ifndef PAINT_H
#define PAINT_H
#include "analysis.h"

int  paint_get(void);                    /* 0 off, 1 the pen, 2 blooms, 3 both */
int  paint_pen_on(void);
const char *paint_next(void);            /* ^D: the next of these, by name */
/* every frame.  playing: auto mode may bring it in; can: now would do;
   moment: a musical one */
void paint_step(const analysis_t *a, int playing, int can, int moment, double dt);

/* iris_w x iris_h palette indices as colors, with the pen's ribbons in them */
void paint_show(const unsigned char *index, const unsigned *lut, unsigned *out);
/* blooms over a 320 x 200 picture of indices.  returns 0 if there are none */
int  paint_blooms(unsigned char *p, int stride);
/* new marks into the board a view grows from: cells lie in columns, tall
   apart, inside a border of one.  d: 2 for a quarter-size board */
void paint_press(int *cells, int tall, int mask, int d);
#endif

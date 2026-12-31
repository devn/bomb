/* blooms: a hit that really stands out (every ten seconds or so) opens a
   big soft mark somewhere on the picture.  marks are palette indices; the
   views melt them (glyphs.c presses them in, sdl.c shows them at once) */
#ifndef BRUSH_H
#define BRUSH_H
#include "analysis.h"

#define BRUSH_W 320
#define BRUSH_H_ 200

void brush_reset(void);
/* one frame.  returns 1 when one opens */
int  brush_step(const analysis_t *a, int on, double dt);
/* for each pixel a palette index and how solid (0 = nothing there).  fresh:
   only what is new, to press into a view.  returns 0 if there is nothing */
int  brush_paint(unsigned char *index, unsigned char *solid, int fresh);

#endif

/* ribbons.h: a view the sound draws by itself.  the pen raises a field of
   heights, which flows and sinks; bomb's palette makes bands of it */
#ifndef RIBBONS_H
#define RIBBONS_H

/* iris_w x iris_h palette colors; 0 = no picture yet */
int  ribbons_show(const unsigned *lut, unsigned *out);
/* a word or picture (0..255), raised for the flow to carry off */
void ribbons_imprint(const unsigned char *img, int w, int h, double strength);
#endif

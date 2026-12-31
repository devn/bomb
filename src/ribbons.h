/* ribbons.h: a view the sound draws by itself.  the live waveform is a
   bright curve; all that it drew before keeps flowing, turning and bending
   away from it, so the last few seconds of music hang on screen as ribbons.
   drawn at iris_w x iris_h, in colors taken from the palette by the pen */
#ifndef RIBBONS_H
#define RIBBONS_H
#include "analysis.h"
#include "voices.h"

/* every frame: what is heard, and the frame's length */
void ribbons_listen(const analysis_t *a, const voices_t *v, int beats, double dt);
/* the picture as 0xffrrggbb through a palette of 256 such; 0 = none yet */
int  ribbons_show(const unsigned *lut, unsigned *out);
/* a word or picture (0..255), laid down as ink for the flow to carry off */
void ribbons_imprint(const unsigned char *img, int w, int h, double strength);
#endif

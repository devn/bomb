/* the arithmetic behind the smooth picture and the melt between views,
   apart from SDL so that it can be tested */
#ifndef PICTURE_H
#define PICTURE_H

/* a 320x200 frame of palette indices interpolated up to w x h.  w and h
   mustn't change between calls.  returns 0 if out of memory */
int picture_scale(const unsigned char *src, int stride,
                  unsigned char *out, int w, int h);

/* one step of the liquid, 320x200 pixels of r, g, b and a spare: carried
   along the contours of lum (swirl) and up its slope (pour), in pixels */
void picture_melt(const float *lum, float (*from)[4], float (*to)[4],
                  float swirl, float pour);

/* the liquid as pixels with alpha, p of the way (0..1) through the melt:
   the new view comes through where it is bright (or dark) first */
void picture_melt_alpha(const float *lum, float (*liquid)[4], double p,
                        int lead_dark, unsigned int *out);

/* the point of the 320x200 picture under a point of the window, when the
   picture is shown zoom times as big and turned deg degrees clockwise */
void picture_point(double zoom, double deg, double *x, double *y);

#endif

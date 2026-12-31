/* field.h: a field of heights that flows.  shown through a palette, height
   becomes bands of color, as in bomb's rugs */
#ifndef FIELD_H
#define FIELD_H

typedef struct {
  int w, h;
  float *now, *spare;          /* w * h heights, from 0 up */
  double unit;                 /* points in half the picture's height */
  int used;                    /* pen.c: when it last drew here */
} field_t;

/* gives f its size, the first time.  returns 0 if it can't */
int  field_make(field_t *f, int w, int h);
void field_clear(field_t *f);
/* every point takes the height of the place it came from.  from: where that
   was, x and y in units from the middle.  each height is then times keep,
   minus less.  melt, 0..1: how much it runs into its neighbors */
void field_flow(field_t *f, void (*from)(double x, double y, double *fx, double *fy),
                double keep, double less, double melt);
/* raise it toward a height (never lower it); cover is how much, 0..1 */
void field_dot(field_t *f, int x, int y, double cover, double height);
void field_line(field_t *f, double x0, double y0, double x1, double y1, double half,
                double cover, double height);
#endif

/* scope.h: the sound drawn over the picture, as a line, ring or bars (F4) */
#ifndef SCOPE_H
#define SCOPE_H
#include "analysis.h"

int  scope_on(void);
int  scope_get(void);
void scope_set(int s);
void scope_next(void);
const char *scope_name(void);
const char *shape_name(int shape);        /* "?" if there is no such one */
void scope_listen(const analysis_t *a, double dt);     /* every frame */
void scope_auto(const analysis_t *a);     /* auto mode picks a shape */
/* into a 320 x 200 picture of palette indices */
void scope_draw(unsigned char *buf, int stride, int heard);
#endif

/* garden.h: the garden, an endless field of petals */
#ifndef GARDEN_H
#define GARDEN_H
#include "analysis.h"

void garden_listen(const analysis_t *a, int beats);
/* another view's picture: for a few seconds its bright parts are filled
   with small petals */
void garden_fill(const unsigned char *pic, int w, int h);
void garden_imprint(const unsigned char *img, int w, int h, double strength);
#endif

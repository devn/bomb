/* garden.h: the living garden, one plant whose flowers never overlap */
#ifndef GARDEN_H
#define GARDEN_H
#include "analysis.h"

void garden_listen(const analysis_t *a, int beats);
/* another view's picture: for a few seconds the garden blooms where it is
   bright and closes where it is dark */
void garden_fill(const unsigned char *pic, int w, int h);
#endif

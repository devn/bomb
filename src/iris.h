/* iris.h: the kaleidoscope tunnel organ */
#ifndef IRIS_H
#define IRIS_H
#include "analysis.h"

#define IRIS_DEFAULT_W 960
#define IRIS_DEFAULT_H 600
extern int iris_w, iris_h;

void iris_listen(const analysis_t *a, int beats);
const unsigned char *iris_pixels(void);   /* iris_w x iris_h, or 0 */
void iris_imprint(const unsigned char *img, int w, int h, double strength);
#endif

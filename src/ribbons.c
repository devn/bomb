/* see ribbons.h */
#include "defs.h"
#include "pen.h"
#include "ribbons.h"
#include "rows.h"
#include "views.h"
#include "iris.h"

static field_t field;
static const pen_way_t way_here = { 4.5, 1, 0 };

/* height to palette: about three times round it from flat to a fresh line */
#define BANDS 700
static int band(float h) { return (int) (h * BANDS) & 255; }

void step_rule_ribbons(int frame, rule_t *p, image8_t *fb) {
  int x, y;
  if (!field_make(&field, iris_w, iris_h)) return;
  pen_step(&field, &way_here);
  for (y = 0; y < fb->height; y++) {     /* a small copy for the rest of bomb */
    const float *i = field.now + (y * field.h / fb->height) * field.w;
    unsigned char *o = fb->p + y * fb->stride;
    for (x = 0; x < fb->width; x++) o[x] = (unsigned char) band(i[x * field.w / fb->width]);
  }
}

typedef struct { const unsigned *lut; unsigned *out; } show_t;

static void show_rows(int from, int upto, void *with) {
  const show_t *s = with;
  int i;
  for (i = from * field.w; i < upto * field.w; i++) s->out[i] = s->lut[band(field.now[i])];
}

int ribbons_show(const unsigned *lut, unsigned *out) {
  show_t s;
  if (!field.now) return 0;
  s.lut = lut; s.out = out;
  rows_do(show_rows, &s, field.h);
  return 1;
}

void ribbons_imprint(const unsigned char *img, int w, int h, double strength) {
  int x, y, x0, x1, y0, y1;
  double s;
  if (!img || !field_make(&field, iris_w, iris_h)) return;
  s = field.h * 0.72 / h;
  if (w * s > field.w) s = (double) field.w / w;
  x0 = (int) (field.w / 2 - w * s / 2); x1 = (int) (field.w / 2 + w * s / 2);
  y0 = (int) (field.h / 2 - h * s / 2); y1 = (int) (field.h / 2 + h * s / 2);
  for (y = y0; y < y1; y++)
    for (x = x0; x < x1; x++) {
      int ix = (int) ((x - x0) / s), iy = (int) ((y - y0) / s), v;
      if (ix >= w) ix = w - 1;
      if (iy >= h) iy = h - 1;
      v = img[iy * w + ix];
      if (v > 40) field_dot(&field, x, y, strength * v / 255, 0.5 + 0.6 * v / 255);
    }
}

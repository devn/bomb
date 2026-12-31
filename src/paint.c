/* see paint.h */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "paint.h"
#include "brush.h"
#include "fx.h"
#include "pen.h"
#include "rows.h"

extern int iris_w, iris_h;

/* ---- what is on ---------------------------------------------------------- */

static int pen_on = 0, blooms = 0;
static fx_auto_t by_auto;
static double present = 0, gone = 1e9;   /* the pen comes and goes gently */

int paint_get(void) { return pen_on + 2 * blooms; }
int paint_pen_on(void) { return pen_on; }

const char *paint_next(void) {
  static const char *names[] = { "off", "the pen", "blooms", "the pen and blooms" };
  int p = (paint_get() + 1) % 4;
  pen_on = p & 1; blooms = p >> 1;
  if (p) fx_by_hand(&by_auto); else { by_auto.on = 0; by_auto.hand = 0; }
  return names[p];
}

void paint_step(const analysis_t *a, int playing, int can, int moment, double dt) {
  if (playing || !by_auto.hand) {
    int was = by_auto.on, on = fx_auto(&by_auto, can, moment, dt, rand);
    if (on && !was) {                    /* mostly the pen, sometimes blooms too */
      int r = rand() % 4;
      pen_on = r != 0;
      blooms = r < 2;
    }
    if (was && !on) pen_on = blooms = 0;
  }
  brush_step(a, blooms, dt);
  present += (pen_on - present) * (1 - exp(-dt / 0.7));
  gone = pen_on ? 0 : gone + dt;
}

/* ---- the pen ------------------------------------------------------------- */

/* half the picture's size: a quarter of the work, and as smooth */
static field_t field;
static const pen_way_t way_here = { 1.1, 0.8 };
#define SHIFT 110                        /* palette steps at a fresh line */

typedef struct { const unsigned char *index; const unsigned *lut; unsigned *out; float k; } show_t;

static void plain_rows(int from, int upto, void *with) {
  const show_t *s = with;
  int i;
  for (i = from * iris_w; i < upto * iris_w; i++) s->out[i] = s->lut[s->index[i]];
}

static void pen_rows(int from, int upto, void *with) {
  const show_t *s = with;
  int x, y;
  for (y = from; y < upto; y++) {
    const unsigned char *in = s->index + y * iris_w;
    unsigned *out = s->out + y * iris_w;
    int fy = y >> 1;
    const float *a = field.now + (fy < field.h ? fy : field.h - 1) * field.w;
    const float *b = (y & 1) && fy + 1 < field.h ? a + field.w : a;
    float now = (a[0] + b[0]) * s->k, next;
    for (x = 0; x + 1 < iris_w; x += 2, now = next) {
      int f = x >> 1;
      next = f + 1 < field.w ? (a[f + 1] + b[f + 1]) * s->k : now;
      out[x] = s->lut[(in[x] + (int) now) & 255];
      out[x + 1] = s->lut[(in[x + 1] + (int) ((now + next) * 0.5f)) & 255];
    }
    if (x < iris_w) out[x] = s->lut[(in[x] + (int) now) & 255];
  }
}

void paint_show(const unsigned char *index, const unsigned *lut, unsigned *out) {
  show_t s;
  int on = gone < 5 && !pen_in_use(&field) && field_make(&field, iris_w / 2, iris_h / 2);
  s.index = index; s.lut = lut; s.out = out;
  s.k = (float) (0.5 * SHIFT * present);
  if (on) pen_step(&field, &way_here);
  rows_do(on ? pen_rows : plain_rows, &s, iris_h);
}

/* ---- marks in the views themselves --------------------------------------- */

/* the way from one palette color to another, whichever is shorter */
static int toward(int from, int to, int m) {
  int d = to - from;
  return d > m / 2 ? d - m - 1 : d < -(m / 2) ? d + m + 1 : d;
}

int paint_blooms(unsigned char *p, int stride) {
  static unsigned char index[BRUSH_W * BRUSH_H_], solid[BRUSH_W * BRUSH_H_];
  int i = 0, x, y;
  if (!brush_paint(index, solid, 0)) return 0;
  for (y = 0; y < BRUSH_H_; y++, p += stride)
    for (x = 0; x < BRUSH_W; x++, i++)
      if (solid[i]) p[x] = (unsigned char) (p[x] + toward(p[x], index[i], 255) * solid[i] / 255);
  return 1;
}

void paint_press(int *cells, int tall, int mask, int d) {
  static unsigned char index[BRUSH_W * BRUSH_H_], solid[BRUSH_W * BRUSH_H_];
  int x, y, m = mask > 0 ? mask : 255;
  int marks = brush_paint(index, solid, 1);
  int line = pen_on && field.now && present > 0.05 && !pen_in_use(&field);
  if (!marks && !line) return;
  for (y = 0; y < BRUSH_H_ / d; y++)
    for (x = 0; x < BRUSH_W / d; x++) {
      int i = y * d * BRUSH_W + x * d, *cell = cells + (x + 1) * tall + y + 1, v = *cell;
      if (line) {                        /* where the pen has just been */
        float h = field.now[(y * d * field.h / BRUSH_H_) * field.w + x * d * field.w / BRUSH_W];
        if (h > 0.6f) v += (int) ((h - 0.6f) * present * m * 0.12f);
      }
      if (marks && solid[i]) v += toward(v, (index[i] * m) >> 8, m) * solid[i] / 320;
      *cell = v < 0 ? v + m + 1 : v > m ? v - m - 1 : v;
    }
}

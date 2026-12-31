/* see field.h */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "field.h"
#include "rows.h"

#define CELL 16                          /* points between places worked out exactly */
#define GRID 256

int field_make(field_t *f, int w, int h) {
  if (f->now) return 1;
  if (w > CELL * (GRID - 2) || h > CELL * (GRID - 2)) return 0;
  f->now = calloc((size_t) w * h, sizeof(float));
  f->spare = calloc((size_t) w * h, sizeof(float));
  if (!f->now || !f->spare) { free(f->now); free(f->spare); f->now = f->spare = 0; return 0; }
  f->w = w; f->h = h; f->unit = h / 2.0;
  return 1;
}

void field_clear(field_t *f) {
  if (f->now) memset(f->now, 0, (size_t) f->w * f->h * sizeof(float));
}

static int grid_x[GRID][GRID], grid_y[GRID][GRID];     /* 16.16 */
typedef struct { field_t *f; float keep, less, melt; } flow_t;

static void flow_rows(int first, int upto, void *with) {
  const flow_t *fl = with;
  const int W = fl->f->w, H = fl->f->h;
  const float *in = fl->f->now, keep = fl->keep, less = fl->less;
  const float sharp = (1 - fl->melt) / 65536, mid = fl->melt / 2;
  int y;
  for (y = first; y < upto; y++) {
    int by = y / CELL, v = y % CELL, bx, x;
    const int *a = grid_x[by], *b = grid_x[by + 1], *c = grid_y[by], *d = grid_y[by + 1];
    float *o = fl->f->spare + y * W;
    for (bx = 0; bx * CELL < W; bx++) {
      int sx = a[bx] + (b[bx] - a[bx]) / CELL * v, ex = a[bx+1] + (b[bx+1] - a[bx+1]) / CELL * v;
      int sy = c[bx] + (d[bx] - c[bx]) / CELL * v, ey = c[bx+1] + (d[bx+1] - c[bx+1]) / CELL * v;
      int dx = (ex - sx) / CELL, dy = (ey - sy) / CELL, x1 = (bx + 1) * CELL;
      if (x1 > W) x1 = W;
      for (x = bx * CELL; x < x1; x++, sx += dx, sy += dy) {
        int ix = sx >> 16, iy = sy >> 16;
        const float *i;
        float u, w, top, low, t;
        /* past an edge the field goes on, mirrored: flowing inward, that is
           what comes in */
        if (ix < 0) ix = -1 - ix;
        if (iy < 0) iy = -1 - iy;
        if (ix > W - 2) ix = 2 * W - 3 - ix;
        if (iy > H - 2) iy = 2 * H - 3 - iy;
        if (ix < 0 || iy < 0 || ix > W - 2 || iy > H - 2) { o[x] = 0; continue; }
        i = in + iy * W + ix;
        /* melting: read nearer the middle of the four points around */
        u = mid + (sx & 65535) * sharp; w = mid + (sy & 65535) * sharp;
        top = i[0] + (i[1] - i[0]) * u;
        low = i[W] + (i[W + 1] - i[W]) * u;
        t = (top + (low - top) * w) * keep - less;
        o[x] = t > 0 ? t : 0;
      }
    }
  }
}

void field_flow(field_t *f, void (*from)(double, double, double *, double *),
                double keep, double less, double melt) {
  flow_t fl;
  float *t;
  int bx, by;
  for (by = 0; by <= f->h / CELL + 1; by++)
    for (bx = 0; bx <= f->w / CELL + 1; bx++) {
      double fx, fy;
      from((bx * CELL - f->w / 2.0) / f->unit, (by * CELL - f->h / 2.0) / f->unit, &fx, &fy);
      grid_x[by][bx] = (int) floor((fx * f->unit + f->w / 2.0) * 65536 + 0.5);
      grid_y[by][bx] = (int) floor((fy * f->unit + f->h / 2.0) * 65536 + 0.5);
    }
  fl.f = f; fl.keep = (float) keep; fl.less = (float) less; fl.melt = (float) melt;
  rows_do(flow_rows, &fl, f->h);
  t = f->now; f->now = f->spare; f->spare = t;
}

void field_dot(field_t *f, int x, int y, double cover, double height) {
  float *i;
  if (x < 0 || y < 0 || x >= f->w || y >= f->h || cover <= 0) return;
  i = f->now + y * f->w + x;
  if (height > *i) *i += (float) ((height - *i) * (cover > 1 ? 1 : cover));
}

/* smooth-edged, across its longer direction */
void field_line(field_t *f, double x0, double y0, double x1, double y1, double half,
                double cover, double height) {
  double dx = x1 - x0, dy = y1 - y0, len = sqrt(dx * dx + dy * dy);
  int steep = fabs(dy) > fabs(dx), a, b, a0, a1;
  double t0 = steep ? y0 : x0, t1 = steep ? y1 : x1, slope, side, r;
  if (len < 1e-6) return;
  side = (steep ? fabs(dy) : fabs(dx)) / len;      /* across it -> along the row */
  r = (half + 0.5) / side;
  a0 = (int) ceil(t0 < t1 ? t0 : t1); a1 = (int) ceil(t0 < t1 ? t1 : t0);
  if (a0 < 0) a0 = 0;
  if (a1 > (steep ? f->h : f->w)) a1 = steep ? f->h : f->w;
  slope = steep ? dx / dy : dy / dx;
  for (a = a0; a < a1; a++) {
    double m = (steep ? x0 : y0) + (a - t0) * slope;
    for (b = (int) ceil(m - r); b <= m + r; b++) {
      double c = half + 0.5 - fabs(b - m) * side;
      if (c > 1) c = 1;
      if (steep) field_dot(f, b, a, c * cover, height); else field_dot(f, a, b, c * cover, height);
    }
  }
}

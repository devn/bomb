/* see brush.h */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "brush.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define W BRUSH_W
#define H BRUSH_H_
#define N 4
#define LIFE 0.9
#define APART 4.0              /* seconds between two, at least */

static struct { double x, y, r, age, turn; int lobes, c; } bloom[N];
static int next = 0, started = 0;
static double since = 1e9;

static double rnd(void) { return (rand() % 10001) / 10000.0; }

void brush_reset(void) {
  int i;
  for (i = 0; i < N; i++) bloom[i].age = 1e9;
  next = 0; since = 1e9; started = 1;
}

int brush_step(const analysis_t *a, int on, double dt) {
  int i, was, tries = 0;
  double dx, dy;
  if (!started) brush_reset();
  for (i = 0; i < N; i++) bloom[i].age += dt;
  since += dt;
  if (!on || !(a->bass_accent || a->jump) || since < APART) return 0;
  since = 0;
  was = (next + N - 1) % N;
  i = next; next = (next + 1) % N;
  do {                                   /* anywhere, but not there again */
    bloom[i].x = 15 + (W - 30) * rnd();
    bloom[i].y = 15 + (H - 30) * rnd();
    dx = bloom[i].x - bloom[was].x; dy = bloom[i].y - bloom[was].y;
  } while (dx * dx + dy * dy < 90 * 90 && ++tries < 20);
  bloom[i].r = 26 + 34 * rnd();
  bloom[i].lobes = 3 + rand() % 5;
  bloom[i].turn = 2 * M_PI * rnd();
  bloom[i].c = rand() & 255;
  bloom[i].age = 0;
  return 1;
}

int brush_paint(unsigned char *index, unsigned char *solid, int fresh) {
  int i, x, y, any = 0;
  if (!started) return 0;
  memset(solid, 0, W * H);
  for (i = 0; i < N; i++) {
    double g = bloom[i].age, r, big, dry;
    int x0, x1, y0, y1;
    if (g >= (fresh ? 0.15 : LIFE)) continue;
    r = bloom[i].r * (0.55 + 0.45 * (1 - exp(-g / 0.12)));     /* it opens */
    dry = fresh ? 1 : (1 - g / LIFE) * (1 - g / LIFE);
    big = r * 1.25;
    x0 = (int) (bloom[i].x - big); x1 = (int) (bloom[i].x + big) + 1;
    y0 = (int) (bloom[i].y - big); y1 = (int) (bloom[i].y + big) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    for (y = y0; y <= y1; y++)
      for (x = x0; x <= x1; x++) {
        double dx = x - bloom[i].x, dy = y - bloom[i].y, d = sqrt(dx * dx + dy * dy), e;
        int s, v;
        d /= r * (1 + 0.22 * cos(bloom[i].lobes * atan2(dy, dx) + bloom[i].turn));
        if (d >= 1) continue;
        e = (1 - d) / 0.6;
        s = (int) (230 * dry * (e < 1 ? e * e * (3 - 2 * e) : 1));
        if (s <= solid[y * W + x]) continue;
        v = (bloom[i].c + (int) (90 * (1 - d))) & 255;
        solid[y * W + x] = (unsigned char) s;
        index[y * W + x] = (unsigned char) (v ? v : 1);
      }
    any = 1;
  }
  return any;
}

/* tests for picture.c, against the plain per-pixel arithmetic it speeds up */
#include "../picture.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OW 960
#define OH 600

static int at(int i, int n, int size, int *frac) {
  double s = (i + 0.5) * size / n - 0.5;
  if (s < 0) s = 0;
  if (s > size - 1.001) s = size - 1.001;
  *frac = (int) ((s - (int) s) * 256);
  return (int) s;
}

static int near_to(int v, int a) {          /* the short way round */
  return v - a > 128 ? v - 256 : a - v > 128 ? v + 256 : v;
}

static void check_scale(const unsigned char *src, int stride) {
  static unsigned char out[OW * OH];
  int x, y;
  assert(picture_scale(src, stride, out, OW, OH));
  for (y = 0; y < OH; y++)
    for (x = 0; x < OW; x++) {
      int fx, fy, x0 = at(x, OW, 320, &fx), y0 = at(y, OH, 200, &fy);
      const unsigned char *r0 = src + y0 * stride + x0, *r1 = r0 + stride;
      int a = r0[0], b = near_to(r0[1], a), c = near_to(r1[0], a), d = near_to(r1[1], a);
      int top = a * 256 + (b - a) * fx, bot = c * 256 + (d - c) * fx;
      assert(out[y * OW + x] == (((top * 256 + (bot - top) * fy + 32768) >> 16) & 255));
    }
}

static void test_scale_matches(void) {
  static unsigned char src[336 * 200];
  int i;
  for (i = 0; i < 336 * 200; i++) src[i] = rand();
  check_scale(src, 336);                     /* noise: every seam */
  for (i = 0; i < 336 * 200; i++) src[i] = i % 336 + i / 336 * 2;
  check_scale(src, 336);                     /* ramps */
  puts("PASS test_scale_matches");
}

static float lum[64000], liq[64000][4], next[64000][4];

static void plain_melt(float swirl, float pour, float (*to)[4]) {
  int x, y, c;
  for (y = 0; y < 200; y++)
    for (x = 0; x < 320; x++) {
      int xm = x > 0 ? x - 1 : x, xp = x < 319 ? x + 1 : x;
      int ym = y > 0 ? y - 1 : y, yp = y < 199 ? y + 1 : y;
      double dx = lum[y * 320 + xp] - lum[y * 320 + xm];
      double dy = lum[yp * 320 + x] - lum[ym * 320 + x];
      double g = sqrt(dx * dx + dy * dy) + 0.03, sx, sy, fx, fy;
      int k;
      dx /= g; dy /= g;
      sx = x - (swirl * dy + pour * dx);
      sy = y - (-swirl * dx + pour * dy);
      if (sx < 0) sx = 0; if (sx > 318.999) sx = 318.999;
      if (sy < 0) sy = 0; if (sy > 198.999) sy = 198.999;
      k = (int) sy * 320 + (int) sx; fx = sx - (int) sx; fy = sy - (int) sy;
      for (c = 0; c < 3; c++)
        to[y * 320 + x][c] = (float)
          ((liq[k][c] * (1 - fx) + liq[k + 1][c] * fx) * (1 - fy) +
           (liq[k + 320][c] * (1 - fx) + liq[k + 321][c] * fx) * fy);
    }
}

static void test_melt_matches(void) {
  static float want[64000][4];
  static unsigned int px[64000];
  static const float push[4][2] = {{3, 1}, {-6, 2}, {40, -30}, {0, 0}};
  int i, c, n, dark;
  for (i = 0; i < 64000; i++) {
    lum[i] = (float) (0.5 + 0.5 * sin(i % 320 * 0.05) * cos(i / 320 * 0.07));
    for (c = 0; c < 3; c++) liq[i][c] = (float) (rand() % 256);
  }
  for (n = 0; n < 4; n++) {
    plain_melt(push[n][0], push[n][1], want);
    picture_melt(lum, liq, next, push[n][0], push[n][1]);
    for (i = 0; i < 64000; i++)
      for (c = 0; c < 3; c++) assert(fabs(want[i][c] - next[i][c]) < 0.05);
  }
  for (dark = 0; dark < 2; dark++)
    for (n = 0; n <= 10; n++) {
      double p = n / 10.0;
      picture_melt_alpha(lum, liq, p, dark, px);
      for (i = 0; i < 64000; i++) {
        double key = dark ? 1 - lum[i] : lum[i];
        double a = 1.0 - (p * 1.6 + key * 0.6 - 0.3);
        if (a > 1) a = 1;
        if (a < 0) a = 0;
        a = a * a * (3 - 2 * a);
        assert(abs((int) (px[i] >> 24) - (int) (a * 255)) <= 1);
        for (c = 0; c < 3; c++)
          assert((px[i] >> (16 - 8 * c) & 255) == (unsigned int) liq[i][c]);
      }
    }
  puts("PASS test_melt_matches");
}

static void test_point(void) {
  double x, y, z, d;
  for (z = 1; z < 1.3; z += 0.1)
    for (d = -5; d <= 5; d += 2.5)
      for (y = 0; y < 200; y += 33)
        for (x = 0; x < 320; x += 33) {
          /* where it is drawn: scaled, then turned clockwise (y is down) */
          double t = d * M_PI / 180, u = (x - 160) * z, v = (y - 100) * z;
          double sx = 160 + u * cos(t) - v * sin(t), sy = 100 + u * sin(t) + v * cos(t);
          picture_point(z, d, &sx, &sy);
          assert(fabs(sx - x) < 1e-6 && fabs(sy - y) < 1e-6);
        }
  puts("PASS test_point");
}

int main(void) {
  test_scale_matches();
  test_melt_matches();
  test_point();
  return 0;
}

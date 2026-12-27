/* see picture.h.  these run on every frame at 80 frames a second, so they
   are laid out for speed: short loops that the compiler can vectorise */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "picture.h"

#define W 320
#define H 200

/* where each of n output pixels falls among the size input pixels */
static int scale_table(int n, int size, int **at, int **frac) {
  int i;
  *at = malloc(sizeof(int) * n);
  *frac = malloc(sizeof(int) * n);
  if (!*at || !*frac) return 0;
  for (i = 0; i < n; i++) {
    double s = (i + 0.5) * size / n - 0.5, max = size - 1.001;
    if (s < 0) s = 0;
    if (s > max) s = max;
    (*at)[i] = (int) s;
    (*frac)[i] = (int) ((s - (int) s) * 256);
  }
  return 1;
}

int picture_scale(const unsigned char *src, int stride,
                  unsigned char *out, int w, int h) {
  static int *x0, *fx, *y0, *fy, *top, *dif, ready = 0;
  int x, y, have = -1;
  if (ready < 0) return 0;
  if (!ready) {
    ready = -1;
    top = malloc(sizeof(int) * w);
    dif = malloc(sizeof(int) * w);
    if (!top || !dif || !scale_table(w, W, &x0, &fx) ||
        !scale_table(h, H, &y0, &fy)) return 0;
    ready = 1;
  }
  for (y = 0; y < h; y++) {
    unsigned char *o = out + y * w;
    int f = fy[y];
    /* the output rows between the same two input rows share the work
       across: only the mix down differs */
    if (y0[y] != have) {
      const unsigned char *r0 = src + y0[y] * stride, *r1 = r0 + stride;
      have = y0[y];
      for (x = 0; x < w; x++) {
        int i = x0[x];
        int a = r0[i], b = r0[i + 1], c = r1[i], d = r1[i + 1];
        /* across the palette's seam (255 next to 0) take the short way */
        if (b - a > 128) b -= 256; else if (a - b > 128) b += 256;
        if (c - a > 128) c -= 256; else if (a - c > 128) c += 256;
        if (d - a > 128) d -= 256; else if (a - d > 128) d += 256;
        top[x] = a * 256 + (b - a) * fx[x];
        dif[x] = c * 256 + (d - c) * fx[x] - top[x];
      }
    }
    for (x = 0; x < w; x++)
      o[x] = (unsigned char) ((top[x] * 256 + dif[x] * f + 32768) >> 16);
  }
  return 1;
}

void picture_melt(const float *lum, float (*from)[4], float (*to)[4],
                  float swirl, float pour) {
  int x, y;
  for (y = 0; y < H; y++) {
    float dxs[W], dys[W], sxs[W], sys[W];
    const float *l = lum + y * W;
    const float *up = y > 0 ? l - W : l, *dn = y < H - 1 ? l + W : l;
    float (*out)[4] = to + y * W;
    dxs[0] = l[1] - l[0];
    dxs[W - 1] = l[W - 1] - l[W - 2];
    for (x = 1; x < W - 1; x++) dxs[x] = l[x + 1] - l[x - 1];
    for (x = 0; x < W; x++) dys[x] = dn[x] - up[x];
    /* where each pixel's liquid comes from.  direction from the shapes,
       speed from the caller: soft-normalised so faint, low-contrast views
       flow as well as bold ones */
    for (x = 0; x < W; x++) {
      float dx = dxs[x], dy = dys[x], sx, sy;
      float g = 1.0f / (sqrtf(dx * dx + dy * dy) + 0.03f);
      dx *= g; dy *= g;
      sx = x - (swirl * dy + pour * dx);
      sy = y - (pour * dy - swirl * dx);
      sx = sx < 0 ? 0 : sx; sxs[x] = sx > W - 1.001f ? W - 1.001f : sx;
      sy = sy < 0 ? 0 : sy; sys[x] = sy > H - 1.001f ? H - 1.001f : sy;
    }
    for (x = 0; x < W; x++) {
      int ix = (int) sxs[x], iy = (int) sys[x], c;
      float fx = sxs[x] - ix, fy = sys[x] - iy;
      const float *s0 = from[iy * W + ix], *s1 = s0 + W * 4;
      float w11 = fx * fy, w01 = fx - w11, w10 = fy - w11, w00 = 1 - fx - w10;
      float t[4];
      for (c = 0; c < 4; c++)
        t[c] = s0[c] * w00 + s0[c + 4] * w01 + s1[c] * w10 + s1[c + 4] * w11;
      memcpy(out[x], t, sizeof(t));
    }
  }
}

void picture_melt_alpha(const float *lum, float (*liquid)[4], double p,
                        int lead_dark, unsigned int *out) {
  float base = (float) (1.3 - p * 1.6 - (lead_dark ? 0.6 : 0));
  float k = lead_dark ? 0.6f : -0.6f;
  int i;
  for (i = 0; i < W * H; i++) {
    float a = base + k * lum[i], r = liquid[i][0], g = liquid[i][1], b = liquid[i][2];
    a = a > 1 ? 1 : a;
    a = a < 0 ? 0 : a;
    a = a * a * (3 - 2 * a);
    /* the mix's rounding may leave a hair outside 0..255 */
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    out[i] = ((unsigned int) (int) (a * 255) << 24) | ((unsigned int) (int) r << 16) |
             ((unsigned int) (int) g << 8) | (unsigned int) (int) b;
  }
}

void picture_point(double zoom, double deg, double *x, double *y) {
  double t = deg * M_PI / 180, c = cos(t) / zoom, s = sin(t) / zoom;
  double u = *x - W / 2, v = *y - H / 2;
  *x = W / 2 + u * c + v * s;
  *y = H / 2 - u * s + v * c;
}

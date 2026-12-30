/* see liquid.h */
#include <math.h>
#include "liquid.h"

liquid_t liquid_now;

#define GLIDE 2.0          /* s to ease into a new look */

static const liquid_look_t plain = { { 1, 0, 0 }, 1, 0, 1, 0, 0, 1 };

static double between(double a, double b, int (*rnd)(void)) {
  return a + (b - a) * (rnd() % 1000) / 1000.0;
}

void liquid_new(liquid_t *l, int glide, double calm, int (*rnd)(void)) {
  static const double odds[LIQ_N] = { 0.36, 0.3, 0.34 };
  liquid_look_t k = plain;
  double sum = 0, r, mix = between(0, 0.4, rnd);
  int i, s = 0, other;
  for (i = 0; i < LIQ_N; i++) if (l->shape != i + 1) sum += odds[i];
  r = between(0, sum, rnd);
  for (i = 0; i < LIQ_N; i++) {
    if (l->shape == i + 1) continue;
    s = i;                             /* the last of them, if rounding runs over */
    if ((r -= odds[i]) < 0) break;
  }
  other = (s + 1 + rnd() % (LIQ_N - 1)) % LIQ_N;
  for (i = 0; i < LIQ_N; i++) k.w[i] = 0;
  k.w[s] = 1 - 0.5 * mix;
  k.w[other] = mix;
  k.size = 0.6 * pow(2.7, between(0, 1, rnd)) * (1 + 0.25 * calm);
  k.ang = between(0, M_PI, rnd);
  k.cross = between(0.15, 1, rnd);
  k.cx = between(-90, 90, rnd);
  k.cy = between(-55, 55, rnd);
  k.speed = between(0.8, 1.25, rnd);
  l->shape = s + 1;
  l->to = k;
  if (!glide) l->is = k;
  l->age = 0;
  l->hold = between(25, 40, rnd) * (1 + 0.5 * calm);
}

void liquid_step(liquid_t *l, int showing, double tempo, double calm, double way,
                 double dt, int (*rnd)(void)) {
  double e = 1 - exp(-dt / GLIDE), rate = 1, t;
  liquid_look_t *k = &l->is, *to = &l->to;
  int i;
  if (showing) {
    if (!l->shape) liquid_new(l, 0, calm, rnd);
    else if ((l->age += dt) > l->hold) liquid_new(l, 1, calm, rnd);
  }
  if (!l->shape) *k = *to = plain;
  else {
    to->ang += 0.03 * dt;              /* the waves come slowly round */
    for (i = 0; i < LIQ_N; i++) k->w[i] += (to->w[i] - k->w[i]) * e;
    k->size += (to->size - k->size) * e;
    k->ang += (to->ang - k->ang) * e;
    k->cross += (to->cross - k->cross) * e;
    k->cx += (to->cx - k->cx) * e;
    k->cy += (to->cy - k->cy) * e;
    k->speed += (to->speed - k->speed) * e;
    rate = k->speed * (tempo > 0 ? (60 + 120 * tempo) / 110 : 0.9) * (1 - 0.35 * calm);
  }
  l->way = way > 1.5 ? 1.5 : way < -1.5 ? -1.5 : way;
  l->clock += rate * way * dt;
  t = l->clock;
  l->ca = cos(k->ang); l->sa = sin(k->ang);
  l->size = l->shape ? k->size * (1 + 0.12 * sin(0.23 * t)) : 1;
  l->mx = k->cx + 25 * sin(0.17 * t);
  l->my = k->cy + 18 * cos(0.21 * t);
  for (i = 0; i < LIQ_EDDIES; i++) {   /* they circle the picture's middle */
    double p = k->ang + i * 2 * M_PI / LIQ_EDDIES + 0.11 * t;
    l->ex[i] = 0.3 * l->mx + 85 * cos(p);
    l->ey[i] = 0.3 * l->my + 50 * sin(p);
  }
}

void liquid_at(const liquid_t *l, double x, double y, double *dx, double *dy) {
  const double *w = l->is.w;
  double c = l->clock;
  *dx = *dy = 0;
  if (w[LIQ_WAVES] > 0.01) {
    double u = l->ca * x + l->sa * y, v = l->ca * y - l->sa * x;
    double a = w[LIQ_WAVES] * sin(v * 0.045 / l->size + c * 1.7);
    double b = w[LIQ_WAVES] * l->is.cross * cos(u * 0.035 / l->size + c * 1.3);
    *dx += l->ca * a - l->sa * b;
    *dy += l->sa * a + l->ca * b;
  }
  if (w[LIQ_RINGS] > 0.01) {           /* in and out, spreading */
    double rx = x - l->mx, ry = y - l->my, r = sqrt(rx * rx + ry * ry);
    double a = w[LIQ_RINGS] * 1.1 * sin(r * 0.05 / l->size - c * 1.8) / (r + 12);
    *dx += rx * a;
    *dy += ry * a;
  }
  if (w[LIQ_POOLS] > 0.01) {           /* neighbours turn opposite ways */
    double px = 0, py = 0, R = 52 * sqrt(l->size), f;
    int i;
    for (i = 0; i < LIQ_EDDIES; i++) {
      double rx = (x - l->ex[i]) / R, ry = (y - l->ey[i]) / R;
      double a = 1.5 * exp(0.5 - (rx * rx + ry * ry) / 2) * (i & 1 ? -1 : 1);
      px -= ry * a;
      py += rx * a;
    }
    f = w[LIQ_POOLS] * l->way / sqrt(1 + (px * px + py * py) / 4);
    *dx += px * f;
    *dy += py * f;
  }
}

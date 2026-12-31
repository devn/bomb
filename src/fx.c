/* see fx.h */
#include <math.h>
#include "fx.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define HW 160.0               /* half the window */
#define HH 100.0
#define LIVE 0.52              /* the live picture's size inside the tunnel */

static double unit(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static double ease(double t) { t = unit(t); return t * t * (3 - 2 * t); }
static double toward(double v, double to, double most) {
  return to > v + most ? v + most : to < v - most ? v - most : to;
}

void fx_step(fx_t *f, const analysis_t *a, double way, int dark, double dt) {
  /* it all slows to a crawl as the music goes silent */
  double heard = unit(a->intensity * 3), beats, want, k = 1 - exp(-dt / 0.12);
  if (dt > 0.1) dt = 0.1;
  beats = (1 + 2 * a->tempo) * dt;                 /* gone by, about */
  if (f->folds && f->folds != f->now) {
    if (f->mirrors_open < 0.01) { f->now = f->was = f->folds; f->turned = 1; }
    else if (f->turned >= 1) { f->was = f->now; f->now = f->folds; f->turned = 0; }
  }
  f->turned = toward(f->turned, 1, dt / 0.8);
  f->mirrors_open = toward(f->mirrors_open, f->folds != 0, dt / 0.9);
  f->tunnel_open = toward(f->tunnel_open, f->tunnel && !dark, dt / (dark ? 0.3 : 0.9));

  f->drift += (0.02 + 0.10 * heard) * beats;
  f->spin += way * (0.02 + heard * (0.07 + 0.22 * a->bass_att)) * beats;
  f->look += (0.02 + heard * (0.08 + 0.12 * a->mid_att)) * beats;
  if (f->spin > 2 * M_PI) f->spin -= 2 * M_PI;
  if (f->spin < 0) f->spin += 2 * M_PI;
  if (f->look > 2 * M_PI) f->look -= 2 * M_PI;
  want = 0.86 + 0.08 * sin(f->drift * 1.7) - 0.24 * heard * unit(2 * a->bass_att - 1);
  if (f->zoom <= 0) f->zoom = want;
  f->zoom += (want - f->zoom) * k;

  if (f->tunnel_open <= 0) {                       /* nothing kept yet */
    f->depth = f->angle = 0;
    f->out = f->tunnel >= 0;
  }
  want = f->tunnel ? f->tunnel * way : f->out > 0.5 ? 1 : -1;
  f->out = toward(f->out, want > 0, dt / 0.6);
  f->speed += ((0.05 + heard * (0.18 + 0.5 * a->bass_att)) - f->speed) * k;
  f->twist = 0.45 * heard * sin(f->drift);
  if (!fx_keep(f)) {
    double d = want * f->speed * beats;
    f->depth += d;
    f->angle += f->twist * d;
  }
  want = LIVE + 0.12 * heard * unit(2 * a->bass_att - 1);
  if (f->live <= 0) f->live = want;
  f->live += (want - f->live) * k;
}

int fx_keep(const fx_t *f) { return f->depth >= FX_STEP || f->depth <= -FX_STEP; }
void fx_kept(fx_t *f) { f->depth = f->angle = 0; }

/* how far from (x,y) the edge of the picture is, in direction t */
static double to_edge(double x, double y, double t) {
  double c = cos(t), s = sin(t), w = HW - 0.6, h = HH - 0.6, l = 1e9, m;
  if (fabs(c) > 1e-6) { m = ((c > 0 ? w : -w) - x) / c; if (m < l) l = m; }
  if (fabs(s) > 1e-6) { m = ((s > 0 ? h : -h) - y) / s; if (m < l) l = m; }
  return l < 0 ? 0 : l;
}

static void corner(fx_vertex_t *v, double x, double y, double px, double py, double alpha) {
  v->x = (float) (HW + x);
  v->y = (float) (HH + y);
  v->u = (float) ((HW + px) / (2 * HW));
  v->v = (float) ((HH + py) / (2 * HH));
  v->alpha = (float) alpha;
  v->shade = 1;
}

int fx_mirrors(const fx_t *f, int folds, fx_vertex_t *v) {
  int i, n = 0;
  double wide, reach, px, py, len, m, off;
  if (folds < 3) folds = 3;
  if (folds > FX_MAX_FOLDS) folds = FX_MAX_FOLDS;
  wide = M_PI / folds;                             /* of one slice */
  reach = 190 / cos(wide / 2);                     /* past the corners */
  /* the slice starts on one side of the picture and reaches across the
     middle to the other; from the middle itself when a tunnel runs there */
  off = 0.5 * (1 - f->tunnel_open);
  px = -off * HW * cos(f->look);
  py = -off * HH * sin(f->look);
  len = to_edge(px, py, f->look - wide / 2);
  m = to_edge(px, py, f->look + wide / 2);
  if (m < len) len = m;
  if (len > reach) len = reach;
  len *= unit(f->zoom);
  for (i = 0; i < 2 * folds; i++, n += 3) {
    double t0 = f->spin + i * wide, t1 = t0 + wide;
    double s0 = f->look + (i & 1 ? 0.5 : -0.5) * wide;
    double s1 = f->look + (i & 1 ? -0.5 : 0.5) * wide;
    corner(v + n, 0, 0, px, py, 1);
    corner(v + n + 1, reach * cos(t0), reach * sin(t0),
           px + len * cos(s0), py + len * sin(s0), 1);
    corner(v + n + 2, reach * cos(t1), reach * sin(t1),
           px + len * cos(s1), py + len * sin(s1), 1);
  }
  return n;
}

/* the whole picture at a size and turn; solid in an oval that fades at its
   rim, and as solid as `outside` beyond that */
static void grid(fx_vertex_t *v, double size, double turn, double inside,
                 double outside, double shade) {
  int i, j;
  double c = size * cos(turn), s = size * sin(turn);
  for (j = 0; j <= FX_NY; j++)
    for (i = 0; i <= FX_NX; i++, v++) {
      double a = 2.0 * i / FX_NX - 1, b = 2.0 * j / FX_NY - 1;
      double x = a * HW, y = b * HH, m = 1 - ease((sqrt(a * a + b * b) - 0.8) / 0.18);
      corner(v, c * x - s * y, s * x + c * y, x, y, outside + (inside - outside) * m);
      v->shade = (float) shade;
    }
}

void fx_past(const fx_t *f, fx_vertex_t *v) {
  /* falling inward, the copies get a little darker the deeper they are */
  double dim = f->depth < 0 ? 0.13 * -f->depth / FX_STEP : 0;
  grid(v, exp(f->depth), f->angle, 1, f->out, 1 - dim);
}

void fx_live(const fx_t *f, fx_vertex_t *v) {
  grid(v, f->live, 0, f->out, 0, 1);
}

void fx_grid_indices(int *ix) {
  int i, j;
  for (j = 0; j < FX_NY; j++)
    for (i = 0; i < FX_NX; i++) {
      int a = j * (FX_NX + 1) + i;
      *ix++ = a; *ix++ = a + 1; *ix++ = a + FX_NX + 1;
      *ix++ = a + 1; *ix++ = a + FX_NX + 2; *ix++ = a + FX_NX + 1;
    }
}

/* ---- when --------------------------------------------------------------- */

static double between(double lo, double hi, int (*rnd)(void)) {
  return lo + (hi - lo) * (rnd() % 1000) / 999;
}

void fx_by_hand(fx_auto_t *s) {
  s->on = s->hand = 1;
  s->left = 60;
  s->wait = 0;
}

void fx_begin(fx_auto_t *s, int (*rnd)(void)) {
  s->on = 1;
  s->hand = 0;
  s->wait = 0;
  s->left = between(15, 30, rnd);
}

int fx_auto(fx_auto_t *s, int can, int moment, double dt, int (*rnd)(void)) {
  if (s->on) {
    if ((s->left -= dt) > 0) return 1;
    s->on = s->hand = 0;
    s->wait = 0;
  }
  if (s->wait == 0) s->wait = between(90, 210, rnd);
  s->wait -= dt;
  if (s->wait > 0) return 0;
  if (!can) { s->wait = 1e-6; return 0; }          /* due, as soon as it may */
  if (!moment && s->wait > -5) return 0;           /* 5 s for one to come */
  fx_begin(s, rnd);
  return 1;
}

static const int folds_list[] = { 0, 3, 4, 5, 6, 8 };
#define N_FOLDS ((int) (sizeof folds_list / sizeof folds_list[0]))

int fx_next_folds(int folds) {
  int i;
  for (i = 0; i < N_FOLDS; i++)
    if (folds_list[i] > folds) return folds_list[i];
  return 0;
}

/* busier music, more slices */
int fx_pick_folds(const analysis_t *a, int (*rnd)(void)) {
  int i = 1 + (int) (3 * unit(a->density) + (rnd() % 1000) / 500.0);
  return folds_list[i >= N_FOLDS ? N_FOLDS - 1 : i];
}

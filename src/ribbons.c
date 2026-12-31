/* see ribbons.h */
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "defs.h"
#include "ribbons.h"

extern int iris_w, iris_h;
extern double warp_zoom, warp_rot, warp_amt;      /* sound_dest.c */
extern double sound_travel_way;
void sound_wave(float *out, int n);

/* a point: red, green, blue (0..1), and how hot from the pen, shown as white */
typedef float ink_t __attribute__((vector_size(16)));
static ink_t *ink = 0, *ink2 = 0;
static unsigned pal[256];                /* the palette last shown with */
static int pal_top = 0;                  /* its brightest color */
static int W, H;
static double unit;                      /* pixels in half the height */

/* what was heard since the last step */
static double heard_dt = 0, kick = 0, hat = 0;
static int q_beats = 0, q_section = 0, idle = 160, since_view = 1000;
static int over = 0;                     /* over another view, not one itself */
static double present = 0, gone = 0;
static analysis_t an;
static double note = 60, tune_on = 0;

/* the flow: eased toward the scene's.  rates are per second */
typedef struct { double zoom, turn, swirl, bend, wave, star; int points; } flow_t;
static flow_t now, to;
static double thrown = 0, spin = 0, clock_ = 0;

/* the pen */
enum { PEN_RING, PEN_SPIRAL, PEN_FLOWER, PEN_LINE, PEN_KNOT, PEN_N };
static int curve = PEN_RING, curve_was = PEN_RING, copies = 1, petals = 5;
static double inward = 0;                /* 0..1: the border is drawn too, to pour in */
static double morph = 1, size = 0.32, size_to = 0.32, pen_hue = 0, drift = 0;
static double peak = 0.05, loud = 0;
static int beats_in_scene = 0;

static double rnd(void) { return (rand() % 10001) / 10000.0; }
static double way(void) { return rand() & 1 ? 1 : -1; }

static void new_scene(void) {
  int p;
  to.zoom = 0.7 + 0.45 * rnd();
  size_to = 0.2 + 0.2 * rnd();
  if (rand() % 4 == 0) {                 /* falls inward, from a wide pen */
    to.zoom = -0.4 - 0.25 * rnd();
    size_to = 0.55;
  }
  to.turn = way() * (0.1 + 0.5 * rnd());
  to.swirl = rand() % 2 ? way() * (0.5 + 1.2 * rnd()) : 0;
  to.bend = 0.04 + 0.16 * rnd();
  to.wave = 2 + 3 * rnd();
  to.star = rand() % 3 ? 0.25 + 0.25 * rnd() : 0;
  now.points = to.points = 3 + rand() % 4;
  now.star = 0;                          /* a new star grows from none */
  do p = rand() % PEN_N; while (p == curve);
  curve_was = curve; curve = p; morph = 0;
  petals = 3 + rand() % 5;
  copies = curve != PEN_SPIRAL && curve != PEN_LINE ? 1 : 1 + rand() % 3;
  beats_in_scene = 0;
}

#define CELL 16                          /* pixels between places worked out exactly */
#define GRID 256

static void start_workers(void);

static int ensure(void) {
  size_t n;
  if (ink) return 1;
  W = iris_w; H = iris_h; n = (size_t) W * H;
  if (W > CELL * (GRID - 2) || H > CELL * (GRID - 2)) return 0;
  if (posix_memalign((void **) &ink, 16, n * sizeof(ink_t))) { ink = 0; return 0; }
  if (posix_memalign((void **) &ink2, 16, n * sizeof(ink_t))) { free(ink); ink = 0; return 0; }
  memset(ink, 0, n * sizeof(ink_t));
  memset(ink2, 0, n * sizeof(ink_t));
  if (!pal_top) {                        /* none yet: greys */
    int i;
    for (i = 0; i < 256; i++) pal[i] = 0xff000000u | i << 16 | i << 8 | i;
    pal_top = 255;
  }
  unit = H / 2.0;
  new_scene();
  now = to; size = size_to; morph = 1;
  start_workers();
  return 1;
}

void ribbons_listen(const analysis_t *a, const voices_t *v, int beats, double dt) {
  an = *a;
  if (dt > 0.1) dt = 0.1;
  if (since_view < 1000) since_view++;
  if (++idle > 160) {                    /* another view is up */
    idle = 160;
    heard_dt = kick = hat = 0; q_beats = q_section = 0;
    return;
  }
  heard_dt += dt;
  if (v->kick > kick) kick = v->kick;
  if (v->hat > hat) hat = v->hat;
  if (v->on) note = v->note;
  tune_on = v->on;
  q_beats += beats;
  q_section |= a->section;
}

/* ---- a few threads, each doing some of the rows ------------------------- */

#define NJOB 4
static void (*job)(int from, int to);
static int job_rows, job_no = 0, job_left = 0, workers = 0;
static pthread_mutex_t job_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t job_start = PTHREAD_COND_INITIALIZER, job_end = PTHREAD_COND_INITIALIZER;

static void share(int i) { job(job_rows * i / (workers + 1), job_rows * (i + 1) / (workers + 1)); }

static void *worker(void *arg) {
  int me = (int) (size_t) arg, seen = 0;
  pthread_mutex_lock(&job_lock);
  for (;;) {
    while (job_no == seen) pthread_cond_wait(&job_start, &job_lock);
    seen = job_no;
    pthread_mutex_unlock(&job_lock);
    share(me);
    pthread_mutex_lock(&job_lock);
    if (--job_left == 0) pthread_cond_signal(&job_end);
  }
  return 0;
}

static void start_workers(void) {
  pthread_t t;
  while (workers < NJOB - 1 && !pthread_create(&t, 0, worker, (void *) (size_t) (workers + 1))) {
    pthread_detach(t);
    workers++;
  }
}

static void rows(void (*what)(int, int), int n) {
  pthread_mutex_lock(&job_lock);
  job = what; job_rows = n; job_left = workers; job_no++;
  pthread_cond_broadcast(&job_start);
  pthread_mutex_unlock(&job_lock);
  share(0);
  pthread_mutex_lock(&job_lock);
  while (job_left) pthread_cond_wait(&job_end, &job_lock);
  pthread_mutex_unlock(&job_lock);
}

/* ---- the flow: every pixel fetches what will be there from where it was -- */

static void where_from(double x, double y, double dt, double *fx, double *fy) {
  double r2 = x * x + y * y, z = now.zoom + warp_zoom * 0.8, t, c, s, k, bx, by;
  z += (z < 0 ? -1.6 : 1.6) * thrown + 0.7 * (an.bass_att - 0.5) * (z < 0 ? -1 : 1);
  if (now.star > 0.01) z *= 1 + now.star * cos(now.points * (atan2(y, x) - spin * 0.4));
  t = (now.turn * sound_travel_way + now.swirl * sound_travel_way * exp(-1.5 * r2)
       + warp_rot) * dt;
  k = exp(-z * dt);
  c = cos(t) * k; s = sin(t) * k;
  bx = (now.bend + 0.2 * warp_amt) * dt * sin(y * now.wave + clock_ * 0.7);
  by = (now.bend + 0.2 * warp_amt) * dt * sin(x * now.wave * 1.2 - clock_ * 0.5);
  *fx = x * c + y * s - bx;
  *fy = y * c - x * s - by;
}

static int grid_x[GRID][GRID], grid_y[GRID][GRID];     /* 16.16 */
static ink_t dries, less;

static void flow_rows(int from, int upto) {
  int y;
  const ink_t none = { 0, 0, 0, 0 };
  for (y = from; y < upto; y++) {
    int by = y / CELL, v = y % CELL, bx, x;
    const int *a = grid_x[by], *b = grid_x[by + 1], *c = grid_y[by], *d = grid_y[by + 1];
    ink_t *o = ink2 + y * W;
    for (bx = 0; bx * CELL < W; bx++) {
      int sx = a[bx] + (b[bx] - a[bx]) / CELL * v, ex = a[bx+1] + (b[bx+1] - a[bx+1]) / CELL * v;
      int sy = c[bx] + (d[bx] - c[bx]) / CELL * v, ey = c[bx+1] + (d[bx+1] - c[bx+1]) / CELL * v;
      int dx = (ex - sx) / CELL, dy = (ey - sy) / CELL, x1 = (bx + 1) * CELL;
      if (x1 > W) x1 = W;
      for (x = bx * CELL; x < x1; x++, sx += dx, sy += dy) {
        int ix = sx >> 16, iy = sy >> 16;
        const ink_t *i;
        float u, w, uw;
        ink_t t;
        /* past an edge the picture goes on, mirrored: flowing inward, that
           is what comes in */
        if (ix < 0) ix = -1 - ix;
        if (iy < 0) iy = -1 - iy;
        if (ix > W - 2) ix = 2 * W - 3 - ix;
        if (iy > H - 2) iy = 2 * H - 3 - iy;
        if (ix < 0 || iy < 0 || ix > W - 2 || iy > H - 2) { o[x] = none; continue; }
        i = ink + iy * W + ix;
        u = (sx & 65535) * (1 / 65536.0f); w = (sy & 65535) * (1 / 65536.0f); uw = u * w;
        t = i[0] * (1 - u - w + uw) + i[1] * (u - uw) + i[W] * (w - uw) + i[W + 1] * uw;
        t = t * dries - less;
        o[x] = (ink_t) ((t > none) & (__typeof__(t > none)) t);   /* not below 0 */
      }
    }
  }
}

static void flow(double dt) {
  int bx, by;
  /* ink dries slowly to nothing; the pen's heat goes at once */
  dries[0] = dries[1] = dries[2] = (float) exp(-dt / (over ? 1.1 : 4.5));
  dries[3] = (float) exp(-dt / 0.07);
  less[0] = less[1] = less[2] = less[3] = (float) (dt * (over ? 0.03 : 0.015));
  for (by = 0; by <= H / CELL + 1; by++)
    for (bx = 0; bx <= W / CELL + 1; bx++) {
      double fx, fy;
      where_from((bx * CELL - W / 2.0) / unit, (by * CELL - H / 2.0) / unit, dt, &fx, &fy);
      grid_x[by][bx] = (int) floor((fx * unit + W / 2.0) * 65536 + 0.5);
      grid_y[by][bx] = (int) floor((fy * unit + H / 2.0) * 65536 + 0.5);
    }
  rows(flow_rows, H);
  { ink_t *t = ink; ink = ink2; ink2 = t; }
}

/* ---- the pen -------------------------------------------------------------- */

/* a palette color, as bright as the palette's others: its dark ones would not
   show, and how much ink there is makes light and dark here */
static ink_t color(double h) {
  double f = floor(h), t = h - f, k;
  unsigned a = pal[(int) f & 255], b = pal[((int) f + 1) & 255];
  ink_t c = { 0, 0, 0, 1 };
  int i; float m = 0;
  for (i = 0; i < 3; i++) {
    int s = 16 - 8 * i;
    c[i] = (float) (((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t);
    if (c[i] > m) m = c[i];
  }
  k = m > 0 ? 0.95 * pal_top / m : 0;
  if (k > 6) k = 6;
  if (k < 1) k = 1;
  for (i = 0; i < 3; i++) c[i] = (float) (c[i] * k / 255);
  return c;
}

static void dot(int x, int y, double cover, ink_t c) {
  ink_t *i;
  if (x < 0 || y < 0 || x >= W || y >= H || cover <= 0) return;
  i = ink + y * W + x;
  *i += (c - *i) * (float) (cover > 1 ? 1 : cover);
}

/* a smooth-edged line, across its longer direction */
static void stroke(double x0, double y0, double x1, double y1, double half, double v,
                   ink_t color) {
  double dx = x1 - x0, dy = y1 - y0, len = sqrt(dx * dx + dy * dy);
  int steep = fabs(dy) > fabs(dx), a, b, a0, a1;
  double t0 = steep ? y0 : x0, t1 = steep ? y1 : x1, slope, side;
  if (len < 1e-6) return;
  side = (steep ? fabs(dy) : fabs(dx)) / len;      /* across it -> along the row */
  a0 = (int) ceil(t0 < t1 ? t0 : t1); a1 = (int) ceil(t0 < t1 ? t1 : t0);
  if (a0 < 0) a0 = 0;
  if (a1 > (steep ? H : W)) a1 = steep ? H : W;
  slope = steep ? dx / dy : dy / dx;
  for (a = a0; a < a1; a++) {
    double m = (steep ? x0 : y0) + (a - t0) * slope;
    double r = (half + 0.5) / side;
    for (b = (int) ceil(m - r); b <= m + r; b++) {
      double c = half + 0.5 - fabs(b - m) * side;
      if (c > 1) c = 1;
      if (steep) dot(b, a, c * v, color); else dot(a, b, c * v, color);
    }
  }
}

#define NP 480                           /* points along the curve */
#define NX 48                            /* more, to join its ends */
static float wav[NP + NX + NP / 4];

/* the newest sound, evened out in size, starting where it rises through 0 */
static void hear(double dt) {
#define RAW 4096
  static float raw[RAW];
  int i, j, at = 0, step = 4, need = (NP + NX + NP / 4) * step;
  double top = 0, low = 0;
  sound_wave(raw, RAW);
  /* the fizz off, which would be a scribble */
  for (i = 0; i < RAW; i++) { low += 0.1 * (raw[i] - low); raw[i] = (float) low; }
  for (low = 0, i = RAW - 1; i >= 0; i--) { low += 0.1 * (raw[i] - low); raw[i] = (float) low; }
  for (i = 0; i < RAW; i++) if (fabs(raw[i]) > top) top = fabs(raw[i]);
  if (top > peak) peak += (top - peak) * (1 - exp(-dt / 0.05));
  else peak += (top - peak) * (1 - exp(-dt / 3.0));
  if (peak < 0.002) peak = 0.002;
  loud += ((top / peak > 1 ? 1 : top / peak) - loud) * (1 - exp(-dt / 0.04));
  if (top < 0.0008) loud *= exp(-dt / 0.2);        /* nothing playing */
  for (i = RAW - need - 1; i > 0; i--) if (raw[i] <= 0 && raw[i + 1] > 0) { at = i; break; }
  for (i = 0; i < NP + NX + NP / 4; i++) {
    double s = 0;
    for (j = 0; j < step; j++) s += raw[at + i * step + j];
    s /= step * peak;
    wav[i] = (float) (s / (0.6 + 0.6 * fabs(s)));
  }
}

static void place(int kind, int i, double w, double *x, double *y) {
  double s = (double) i / NP, t = 2 * M_PI * s, r, big = size * (1 + 0.55 * thrown);
  double high = 0.07 + 0.13 * size;
  switch (kind) {
  case PEN_RING: r = big + high * w; break;
  case PEN_SPIRAL: t = 2 * M_PI * 2.2 * s; r = big * (0.15 + 1.25 * s) + high * 0.8 * w; break;
  case PEN_FLOWER: r = big * (0.8 + 0.4 * cos(petals * t)) + high * 0.8 * w; break;
  case PEN_LINE:
    *x = (2 * s - 1) * 1.95;              /* from edge to edge, at any angle */
    *y = (0.3 + 0.3 * thrown) * w;
    return;
  default:                               /* the sound against itself */
    *x = big * 1.5 * w; *y = big * 1.5 * wav[(i + NP / 4) % (NP + NP / 4)];
    return;
  }
  *x = r * cos(t); *y = r * sin(t);
}

static void draw(void) {
  static double px[NP + 1], py[NP + 1];
  int i, c;
  double m = morph * morph * (3 - 2 * morph), v = 0.25 + 0.75 * loud;
  double half = H / 600.0 * (0.8 + 0.9 * loud + 1.2 * thrown);
  if (over) { v *= 0.9 * present; half *= 0.85; }
  if (loud < 0.02 || v < 0.01) return;
  v *= loud < 0.1 ? loud * 10 : 1;
  for (i = 0; i <= NP; i++) {
    double x, y, x2, y2, w = wav[i % NP];
    /* a closed curve's last stretch leads into its first */
    if (i % NP < NX) { double k = (double) (i % NP) / NX; w = w * k + wav[NP + i % NP] * (1 - k); }
    place(curve, i, w, &x, &y);
    if (m < 1) { place(curve_was, i, w, &x2, &y2); x = x2 + (x - x2) * m; y = y2 + (y - y2) * m; }
    px[i] = x; py[i] = y;
  }
  for (c = 0; c < copies; c++) {
    double t = spin + 2 * M_PI * c / copies / (curve == PEN_LINE ? 2 : 1), cs = cos(t), sn = sin(t);
    double ox = 0, oy = 0;
    for (i = 0; i <= NP; i++) {
      double x = (px[i] * cs - py[i] * sn) * unit + W / 2.0;
      double y = (px[i] * sn + py[i] * cs) * unit + H / 2.0;
      if (i) {
        double h = pen_hue + drift + 34 * sin(2 * M_PI * i / NP * 2) + c * 30;
        stroke(ox, oy, x, y, half, v, color(h));
        /* a hi-hat strings beads along it */
        if (hat > 0.2 && i % 40 == 0) {
          int a, b, r = (int) (H / 200.0 * (1 + hat)) + 1;
          ink_t bead = color(h + 60);
          for (b = -r; b <= r; b++) for (a = -r; a <= r; a++)
            dot((int) x + a, (int) y + b, r + 0.5 - sqrt(a * a + b * b), bead);
        }
      }
      ox = x; oy = y;
    }
  }
}

/* the sound round the picture's border, for flows that run inward */
static void draw_border(void) {
  double round = 2.0 * (W + H), ox = 0, oy = 0, v = (0.25 + 0.75 * loud) * inward;
  int i;
  if (over || loud < 0.02 || v < 0.02) return;       /* no frame round other views */
  for (i = 0; i <= NP; i++) {
    double w = wav[i % NP], at = round * i / NP, in, x, y;
    if (i % NP < NX) { double k = (double) (i % NP) / NX; w = w * k + wav[NP + i % NP] * (1 - k); }
    in = 2 + unit * (0.05 + 0.05 * w + 0.12 * thrown);
    if (at < W) { x = at; y = in; }
    else if (at < W + H) { x = W - in; y = at - W; }
    else if (at < 2 * W + H) { x = 2 * W + H - at; y = H - in; }
    else { x = in; y = round - at; }
    if (i) stroke(ox, oy, x, y, H / 600.0 * (1.2 + loud), v,
                  color(pen_hue + drift + 60 + 34 * sin(4 * M_PI * i / NP)));
    ox = x; oy = y;
  }
}

static int advance(void) {
  double dt = heard_dt > 0 ? heard_dt : 1.0 / 60, k, d;
  if (!ensure()) return 0;
  if (idle >= 160) memset(ink, 0, (size_t) W * H * sizeof(ink_t));   /* long ago */
  idle = 0;
  if (dt > 0.1) dt = 0.1;
  beats_in_scene += q_beats;
  if (beats_in_scene >= 32 || (q_section && beats_in_scene >= 4)) new_scene();
  k = 1 - exp(-dt / 0.8);
  now.zoom += (to.zoom - now.zoom) * k; now.turn += (to.turn - now.turn) * k;
  now.swirl += (to.swirl - now.swirl) * k; now.bend += (to.bend - now.bend) * k;
  now.wave += (to.wave - now.wave) * k; now.star += (to.star - now.star) * k;
  size += (size_to - size) * k;
  inward += ((to.zoom < 0) - inward) * k;
  morph += dt / 1.5; if (morph > 1) morph = 1;
  if (kick * kick > thrown) thrown = kick * kick;
  clock_ += dt;
  spin += dt * (0.25 + 0.5 * an.intensity) * (now.turn < 0 ? -1 : 1);
  drift += dt * (5 + 10 * an.intensity);
  if (tune_on) {                         /* an octave is once round the palette */
    d = fmod(note / 12.0 * 256 - pen_hue, 256);
    if (d > 128) d -= 256; else if (d < -128) d += 256;
    pen_hue += d * (1 - exp(-dt / 0.06));
  }
  hear(dt);
  flow(dt);
  draw();
  draw_border();
  thrown *= exp(-dt / 0.16);
  heard_dt = kick = hat = 0; q_beats = q_section = 0;
  return 1;
}

void step_rule_ribbons(int frame, rule_t *p, image8_t *fb) {
  int x, y;
  since_view = 0;
  over = 0;
  if (!advance()) return;

  /* a small copy for the rest of bomb, light and dark as palette indices */
  for (y = 0; y < fb->height; y++) {
    const ink_t *i = ink + (y * H / fb->height) * W;
    unsigned char *o = fb->p + y * fb->stride;
    for (x = 0; x < fb->width; x++) {
      const float *c = (const float *) (i + x * W / fb->width);
      float l = (c[0] + c[1] + c[2]) * 110;
      o[x] = l > 255 ? 255 : (unsigned char) l;
    }
  }
}

static unsigned *shown;
static float show_k;

static void show_rows(int from, int upto) {
  int i;
  for (i = from * W; i < upto * W; i++) {
    const ink_t full = { 255, 255, 255, 255 };
    ink_t v = ink[i];
    v = (v + (1 - v) * (v[3] * 0.35f)) * show_k;
    v = (ink_t) (((v < full) & (__typeof__(v < full)) v) | ((v >= full) & (__typeof__(v < full)) full));
    shown[i] = 0xff000000u | (int) v[0] << 16 | (int) v[1] << 8 | (int) v[2];
  }
}

static int take_palette(const unsigned *lut) {
  int i, s, top = 0;
  for (i = 0; i < 256; i++) {
    pal[i] = lut[i];
    for (s = 0; s < 24; s += 8) { int v = (lut[i] >> s) & 255; if (v > top) top = v; }
  }
  /* a palette fading to black takes the ink on screen with it */
  show_k = top < 100 ? top * 2.55f : 255;
  pal_top = top < 100 ? 100 : top;
  return top;
}

int ribbons_show(const unsigned *lut, unsigned *out) {
  if (!ink) return 0;
  take_palette(lut);
  shown = out;
  rows(show_rows, H);
  return 1;
}

/* ---- over another view --------------------------------------------------- */

static float poured;

static void over_rows(int from, int upto) {
  int i;
  for (i = from * W; i < upto * W; i++) {
    unsigned p = shown[i];
    ink_t v = ink[i], b;
    float m, k;
    if (poured > 0) {
      ink_t was = { (float) (p >> 16 & 255), (float) (p >> 8 & 255), (float) (p & 255), 0 };
      v += (was * (1 / 255.0f) - v) * poured;
      ink[i] = v;
    }
    m = v[0] > v[1] ? v[0] : v[1];
    if (v[2] > m) m = v[2];
    if (m < 0.004f) continue;
    if (m > 1) m = 1;
    b = (ink_t) { (float) (p >> 16 & 255), (float) (p >> 8 & 255), (float) (p & 255), 0 };
    k = v[3] * 0.35f;
    v = (v + (1 - v) * k) * show_k + b * ((1 - m) * (1 - k));
    shown[i] = 0xff000000u | (unsigned) (v[0] > 255 ? 255 : v[0]) << 16
             | (unsigned) (v[1] > 255 ? 255 : v[1]) << 8 | (unsigned) (v[2] > 255 ? 255 : v[2]);
  }
}

int ribbons_over(const unsigned *lut, unsigned *picture, int on, int burst) {
  double dt = heard_dt > 0 ? heard_dt : 1.0 / 60;
  if (since_view < 8) return 0;          /* it is running as a view just now */
  gone = on ? 0 : gone + dt;
  if (gone > 5) { present = 0; return 0; }       /* and all of it has dried */
  present += ((on ? 1 : 0) - present) * (1 - exp(-dt / 0.7));
  if (!on && present < 0.01) present = 0;
  over = 1;
  take_palette(lut);
  if (!advance()) return 0;
  poured = burst ? (float) (0.7 * present) : 0;
  shown = picture;
  rows(over_rows, H);
  return 1;
}

int ribbons_marks(unsigned char *index, unsigned char *solid) {
  int x, y, any = 0;
  double c = pen_hue + drift;
  int v = (int) (c - 256 * floor(c / 256));
  if (!ink || !over || present < 0.05 || idle > 4) return 0;
  for (y = 0; y < 200; y++)
    for (x = 0; x < 320; x++) {
      int sx = x * W / 320, sy = y * H / 200, i = sy * W + sx, s;
      float h = ink[i][3];
      if (sx + 1 < W && ink[i + 1][3] > h) h = ink[i + 1][3];
      if (sy + 1 < H && ink[i + W][3] > h) h = ink[i + W][3];
      s = (int) (h * 90 * present);
      if (s < 12 || s <= solid[y * 320 + x]) continue;
      solid[y * 320 + x] = (unsigned char) (s > 255 ? 255 : s);
      index[y * 320 + x] = (unsigned char) (v ? v : 1);
      any = 1;
    }
  return any;
}

void ribbons_imprint(const unsigned char *img, int w, int h, double strength) {
  int x, y, x0, x1, y0, y1;
  double s;
  if (!ensure() || !img) return;
  s = H * 0.72 / h;
  if (w * s > W) s = (double) W / w;
  x0 = (int) (W / 2 - w * s / 2); x1 = (int) (W / 2 + w * s / 2);
  y0 = (int) (H / 2 - h * s / 2); y1 = (int) (H / 2 + h * s / 2);
  for (y = y0; y < y1; y++)
    for (x = x0; x < x1; x++) {
      int ix = (int) ((x - x0) / s), iy = (int) ((y - y0) / s), v;
      if (ix >= w) ix = w - 1;
      if (iy >= h) iy = h - 1;
      v = img[iy * w + ix];
      if (v > 40) {
        ink_t c = color(pen_hue + drift + 128 + v / 8.0) * (v / 255.0f);
        c[3] = 0;
        dot(x, y, strength * v / 255, c);
      }
    }
}

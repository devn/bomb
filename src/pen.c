/* see pen.h */
#include <math.h>
#include <stdlib.h>
#include "pen.h"
#include "sdl_bomb.h"
#include "sound_dest.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* what was heard since the last step */
static double heard_dt = 0, kick = 0, hat = 0;
static int q_beats = 0, q_section = 0, tick = 1000, stepped = 0;
static const field_t *drew_in = 0;
static analysis_t an;
static double note = 60, tune_on = 0;

/* the flow: eased toward the scene's.  rates are per second */
typedef struct { double zoom, turn, swirl, bend, wave, star; int points; } scene_t;
static scene_t now, to;
static double thrown = 0, spin = 0, clock_ = 0, step_dt = 0;

/* the pen */
enum { PEN_RING, PEN_SPIRAL, PEN_FLOWER, PEN_LINE, PEN_KNOT, PEN_N };
static int curve = PEN_RING, curve_was = PEN_RING, copies = 1, petals = 5;
static double morph = 1, size = 0.32, size_to = 0.32, tune_at = 0;
static double peak = 0.05, loud = 0;
static int beats_in_scene = 0, started = 0;

/* where its middle is and how fast it goes.  ROAM: no farther, so that most
   of a curve stays on the picture */
#define ROAM_X 1.05
#define ROAM_Y 0.5
static double at_x = 0, at_y = 0, vel_x = 0, vel_y = 0;
static double restless = 0, lean_x = 0, lean_y = 0;     /* see drift() */

static double rnd(void) { return (rand() % 10001) / 10000.0; }
static double way(void) { return rand() & 1 ? 1 : -1; }

static void new_scene(void) {
  int p;
  to.zoom = 0.7 + 0.45 * rnd();
  size_to = 0.2 + 0.2 * rnd();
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

void pen_listen(const analysis_t *a, const voices_t *v, int beats, double dt) {
  an = *a;
  if (dt > 0.1) dt = 0.1;
  if (++tick - stepped > PEN_AWAY) {     /* nobody is drawing */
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

int pen_in_use(const field_t *f) { return drew_in && drew_in != f && tick - stepped < 8; }

void pen_spot(double *x, double *y) { *x = at_x; *y = at_y; }

/* a value that strays from 0 and comes back, never in the same way: mostly
   within 1, now and then past 2.  secs: about how long it stays on one side */
static void drift(double *x, double secs, double dt) {
  double push = (rnd() + rnd() + rnd() + rnd() - 2) * 1.732;
  *x += -*x * dt / secs + push * sqrt(2 * dt / secs);
}

/* it rests in the middle until it gets restless, then leans out some way, the
   farther the more restless it is, and settles again.  lively music and new
   sections stir it; in calm music everything takes longer */
static void roam(int roams, double dt) {
  double calm = 1 + 0.8 * an.beatless;
  double pull = (0.7 + 0.6 * an.intensity) / calm, out;
  if (!roams) { at_x = at_y = vel_x = vel_y = 0; return; }
  drift(&restless, 9 * calm, dt);
  drift(&lean_x, 7 * calm, dt);
  drift(&lean_y, 5 * calm, dt);
  if (q_section) restless += 0.8;
  out = (restless - 0.6 + 0.4 * an.intensity) / 1.1;
  out = out < 0 ? 0 : out > 1 ? 1 : out * out * (3 - 2 * out);
  vel_x += dt * pull * (pull * (out * ROAM_X * tanh(1.3 * lean_x) - at_x) - 2 * vel_x);
  vel_y += dt * pull * (pull * (out * ROAM_Y * tanh(1.3 * lean_y) - at_y) - 2 * vel_y);
  at_x += dt * vel_x; at_y += dt * vel_y;
}

/* where what will be at x, y is now.  it flows round the pen's middle */
static void where_from(double x, double y, double *fx, double *fy) {
  double dt = step_dt, r2 = (x -= at_x, y -= at_y, x * x + y * y), z = now.zoom + warp_zoom * 0.8, t, c, s, k, bx, by;
  z += 1.6 * thrown + 0.7 * (an.bass_att - 0.5);
  if (now.star > 0.01) z *= 1 + now.star * cos(now.points * (atan2(y, x) - spin * 0.4));
  t = (now.turn * sound_travel_way + now.swirl * sound_travel_way * exp(-1.5 * r2)
       + warp_rot) * dt;
  k = exp(-z * dt);
  c = cos(t) * k; s = sin(t) * k;
  bx = (now.bend + 0.2 * warp_amt) * dt * sin(y * now.wave + clock_ * 0.7);
  by = (now.bend + 0.2 * warp_amt) * dt * sin(x * now.wave * 1.2 - clock_ * 0.5);
  *fx = at_x + x * c + y * s - bx;
  *fy = at_y + y * c - x * s - by;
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
    /* from edge to edge, at any angle, wherever its middle is */
    *x = (2 * s - 1) * (1.95 + sqrt(at_x * at_x + at_y * at_y));
    *y = (0.3 + 0.3 * thrown) * w;
    return;
  default:                               /* the sound against itself */
    *x = big * 1.5 * w; *y = big * 1.5 * wav[(i + NP / 4) % (NP + NP / 4)];
    return;
  }
  *x = r * cos(t); *y = r * sin(t);
}

/* the sound at point i.  a closed curve's last stretch leads into its first */
static double wave_at(int i) {
  double k;
  i %= NP;
  if (i >= NX) return wav[i];
  k = (double) i / NX;
  return wav[i] * k + wav[NP + i] * (1 - k);
}

/* the tune sets how high the pen draws, and so the color of its line */
static double height(double along) {
  return 0.75 + 0.35 * (0.5 - 0.5 * cos(2 * M_PI * tune_at)) + 0.1 * sin(4 * M_PI * along);
}

static void draw(field_t *f, double fine) {
  static double px[NP + 1], py[NP + 1];
  int i, c;
  double m = morph * morph * (3 - 2 * morph), v = 0.35 + 0.65 * loud;
  double half = fine * f->h / 600.0 * (0.9 + 0.9 * loud + 1.4 * thrown);
  double mx = f->w / 2.0 + at_x * f->unit, my = f->h / 2.0 + at_y * f->unit;
  if (loud < 0.02) return;
  v *= loud < 0.1 ? loud * 10 : 1;
  for (i = 0; i <= NP; i++) {
    double x2, y2, w = wave_at(i);
    place(curve, i, w, &px[i], &py[i]);
    if (m < 1) {
      place(curve_was, i, w, &x2, &y2);
      px[i] = x2 + (px[i] - x2) * m; py[i] = y2 + (py[i] - y2) * m;
    }
  }
  for (c = 0; c < copies; c++) {
    double t = spin + 2 * M_PI * c / copies / (curve == PEN_LINE ? 2 : 1), cs = cos(t), sn = sin(t);
    double ox = 0, oy = 0;
    for (i = 0; i <= NP; i++) {
      double x = (px[i] * cs - py[i] * sn) * f->unit + mx;
      double y = (px[i] * sn + py[i] * cs) * f->unit + my;
      double h = height((double) i / NP);
      if (i) field_line(f, ox, oy, x, y, half, v, h);
      /* a hi-hat strings beads along it */
      if (i && hat > 0.2 && i % 40 == 0) {
        int a, b, r = (int) (f->h / 200.0 * (1 + hat)) + 1;
        for (b = -r; b <= r; b++) for (a = -r; a <= r; a++) {
          double in = r + 0.5 - sqrt(a * a + b * b);
          field_dot(f, (int) x + a, (int) y + b, in, h + 0.25 * in / r);
        }
      }
      ox = x; oy = y;
    }
  }
}

static void ease(double *x, double goal, double k) { *x += (goal - *x) * k; }

void pen_step(field_t *f, const pen_way_t *w) {
  double dt = heard_dt > 0 ? heard_dt : 1.0 / 60, k, d;
  if (!started) { started = 1; new_scene(); now = to; size = size_to; morph = 1; }
  if (tick - f->used > PEN_AWAY) field_clear(f);     /* what is there is old */
  f->used = stepped = tick; drew_in = f;
  if (dt > 0.1) dt = 0.1;
  step_dt = dt;
  beats_in_scene += q_beats;
  if (beats_in_scene >= 32 || (q_section && beats_in_scene >= 4)) new_scene();
  k = 1 - exp(-dt / 0.8);
  ease(&now.zoom, to.zoom, k); ease(&now.turn, to.turn, k); ease(&now.swirl, to.swirl, k);
  ease(&now.bend, to.bend, k); ease(&now.wave, to.wave, k); ease(&now.star, to.star, k);
  ease(&size, size_to, k);
  morph += dt / 1.5; if (morph > 1) morph = 1;
  if (kick * kick > thrown) thrown = kick * kick;
  clock_ += dt;
  spin += dt * (0.25 + 0.5 * an.intensity) * (now.turn < 0 ? -1 : 1);
  if (tune_on) {                         /* round once an octave */
    d = fmod(note / 12.0 - tune_at, 1);
    if (d > 0.5) d -= 1; else if (d < -0.5) d += 1;
    tune_at += d * (1 - exp(-dt / 0.06));
  }
  roam(w->roams, dt);
  hear(dt);
  field_flow(f, where_from, exp(-dt / w->dries), dt * 0.012, 0.25);
  draw(f, w->fine);
  thrown *= exp(-dt / 0.16);
  heard_dt = kick = hat = 0; q_beats = q_section = 0;
}

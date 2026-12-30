/* see mover.h */
#include <math.h>
#include <stdlib.h>
#include "mover.h"

#define W MOVER_W
#define H MOVER_H_
#define TAU 6.2831853f

const char *mover_name[MOVER_N] = {
  "mandala", "moire", "spiral", "plate", "eyes", "tiles", "stripes"
};

static int kind = 0, from = -1;
static double fade = 1;                  /* 0..1, from the last kind to this */
static double go = 0;                    /* how far it has travelled */
static double turn = 0, kick = 0;        /* a beat's push, easing off */
static double way = 1, swell = 0, sharp = 0;
static float sines[1024], rad[W * H], ang[W * H], lrad[W * H];
static int ready = 0;
static double in_int = 0, in_bass = 0, since = 0;
static int q_beats = 0, q_accent = 0, q_section = 0;

/* floorf as an int; where the processor has no instruction for it, without
   the call it would be */
#if defined(__SSE4_1__) || defined(__aarch64__)
static int down(float v) { return (int) floorf(v); }
#else
static int down(float v) { int i = (int) v; return i - (v < i); }
#endif
static float sn(float x) { return sines[down(x * 162.97466f) & 1023]; }
static float cs(float x) { return sn(x + 1.5707963f); }

static void prepare(void) {
  int i, x, y;
  for (i = 0; i < 1024; i++) sines[i] = (float) sin(i * TAU / 1024);
  for (y = 0; y < H; y++)
    for (x = 0; x < W; x++) {
      float u = (x - W / 2 + 0.5f) / (H / 2), v = (y - H / 2 + 0.5f) / (H / 2);
      i = y * W + x;
      rad[i] = sqrtf(u * u + v * v);
      ang[i] = atan2f(v, u);
      lrad[i] = logf(rad[i]);
    }
  ready = 1;
}

/* ---- the kinds: brightness -1..1 at a place, before the contrast ------ */

static void mandala(float *o) {
  float t = (float) go, tu = (float) turn, s = 1 - 0.18f * (float) swell;
  int i, n = 8;
  for (i = 0; i < W * H; i++) {
    float r = rad[i] * s, a = ang[i] + tu;
    float petal = cs(n * a), twice = cs(2 * n * a - 3 * tu);
    o[i] = 0.75f * sn(9 * r - 2.2f * t + 1.6f * petal * r) +
           0.55f * sn(5 * r * (1 + 0.35f * twice) + 1.3f * t);
  }
}

static void moire(float *o) {
  float t = (float) go, k = 24 - 4 * (float) swell;
  float ax = 0.55f * sn(0.31f * t), ay = 0.35f * cs(0.43f * t);
  float bx = 0.55f * sn(0.37f * t + 2), by = 0.35f * cs(0.29f * t + 1);
  int x, y;
  for (y = 0; y < H; y++)
    for (x = 0; x < W; x++) {
      float u = (x - W / 2) / 100.0f, v = (y - H / 2) / 100.0f;
      float p = sqrtf((u - ax) * (u - ax) + (v - ay) * (v - ay));
      float q = sqrtf((u - bx) * (u - bx) + (v - by) * (v - by));
      o[y * W + x] = 1.3f * sn(k * p - 1.5f * t) * sn(k * q + 1.1f * t);
    }
}

static void spiral(float *o) {
  float t = (float) go, tu = (float) turn;
  float wind = 5 + 1.5f * sn(0.23f * t);
  int i;
  for (i = 0; i < W * H; i++) {
    float l = lrad[i], a = ang[i] + tu;
    o[i] = 1.4f * sn(4 * a + wind * l - 2.4f * t) * sn(6 * a - 4 * l + 1.1f * t);
  }
}

/* sand on a ringing plate: bright along the lines that stay still */
static void plate(float *o) {
  float t = 0.25f * (float) go, b = 1 + 0.12f * (float) swell;
  float n = 3 + 1.6f * sn(0.7f * t), m = 5 + 2 * sn(0.45f * t + 1);
  float cn[W], cm[W], dn[H], dm[H];
  int x, y;
  for (x = 0; x < W; x++) {
    float u = (x - W / 2) / 100.0f * b;
    cn[x] = cs(n * u * 1.5708f); cm[x] = cs(m * u * 1.5708f);
  }
  for (y = 0; y < H; y++) {
    float v = (y - H / 2) / 100.0f * b;
    dn[y] = cs(n * v * 1.5708f); dm[y] = cs(m * v * 1.5708f);
  }
  for (y = 0; y < H; y++)
    for (x = 0; x < W; x++)
      o[y * W + x] = 1 - 5.5f * fabsf(cn[x] * dm[y] - cm[x] * dn[y]);
}

/* an eye with an eye in its pupil, and so on: you fall in */
#define EYE_IN 0.22f                     /* the next eye's size in this one's */
static void eyes(float *o) {
  float in = (float) (0.28 * go - floor(0.28 * go));
  float size = 2 * powf(EYE_IN, -in), open = 1 - 0.3f * (float) kick;
  int x, y, k;
  for (y = 0; y < H; y++)
    for (x = 0; x < W; x++) {
      float u = (x - W / 2 + 0.5f) / 100 / size, v = (y - H / 2 + 0.5f) / 100 / size;
      float a = ang[y * W + x], c = -1;
      for (k = 0; k < 4; k++) {
        float lid = 0.62f * (1 - u * u) * open, r = sqrtf(u * u + v * v);
        float edge = lid - fabsf(v);
        if (edge < 0) {
          break;
        }
        if (edge < 0.06f) { c = 1; break; }
        if (r > 0.46f) { c = 0.35f; break; }
        if (r > 0.42f) { c = -1; break; }
        if (r > EYE_IN) { c = 0.9f * sn(24 * a + 3 * sn(9 * r) + (float) turn * 6); break; }
        u /= EYE_IN; v /= EYE_IN;
      }
      o[y * W + x] = c;
    }
}

static unsigned hash(int x, int y, int n) {
  unsigned h = (unsigned) x * 374761393u + (unsigned) y * 668265263u + (unsigned) n * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
/* arcs that join up into a maze; now and then a tile turns */
static void tiles(float *o) {
  float t = (float) go, dx = 0.35f * t, dy = 0.6f * sn(0.2f * t);
  float size = 2.6f - 0.35f * (float) swell;
  int x, y;
  for (y = 0; y < H; y++) {
    float v = (y - H / 2) / 100.0f * size + dy, c = 1, s = 0;
    int j = down(v), last = 0, turned = 0;
    v -= j + 0.5f;
    for (x = 0; x < W; x++) {
      float u = (x - W / 2) / 100.0f * size + dx, w = v, d1, d2;
      int i = down(u);
      if (x == 0 || i != last) {         /* the next tile along */
        float when = 0.4f * t + (hash(i, j, 0) & 255) / 256.0f, p;
        int step = down(when);
        last = i;
        when -= step;
        p = when < 0.2f ? when * 5 : 1;  /* a quarter turn, then it rests */
        p = (p * p * (3 - 2 * p) - 1 + (step & 1) + (hash(i, j, 1) & 1)) * TAU / 4;
        turned = p != 0;
        c = cs(p); s = sn(p);
      }
      u -= i + 0.5f;
      if (turned) {
        float q = u * c - w * s;
        w = u * s + w * c; u = q;
      }
      d1 = fabsf(sqrtf((u + 0.5f) * (u + 0.5f) + (w + 0.5f) * (w + 0.5f)) - 0.5f);
      d2 = fabsf(sqrtf((u - 0.5f) * (u - 0.5f) + (w - 0.5f) * (w - 0.5f)) - 0.5f);
      if (d2 < d1) d1 = d2;
      o[y * W + x] = 1 - 8 * d1;
    }
  }
}

static void stripes(float *o) {
  float t = (float) go, b = 2.2f + 1.6f * (float) swell;
  float row[H], col[W];
  int x, y;
  for (y = 0; y < H; y++) row[y] = b * sn(y * 0.024f + 0.8f * t);
  for (x = 0; x < W; x++) col[x] = x * 0.13f + 1.8f * sn(x * 0.021f - 0.6f * t);
  for (y = 0; y < H; y++)
    for (x = 0; x < W; x++)
      o[y * W + x] = 1.4f * sn(col[x] + row[y] * (1 + 0.5f * sn((x + y) * 0.013f + 0.3f * t)));
}

static void (*const draw[MOVER_N])(float *) = {
  mandala, moire, spiral, plate, eyes, tiles, stripes
};

/* ---- the show --------------------------------------------------------- */

void mover_show(int k) {
  k = ((k % MOVER_N) + MOVER_N) % MOVER_N;
  if (k == kind) return;
  from = kind;
  kind = k;
  fade = 0;
  since = 0;
}
int mover_kind(void) { return kind; }
void mover_start(int k) {
  mover_show(k);
  fade = 1;
  since = kick = 0;
  q_beats = q_accent = q_section = 0;
}

void mover_listen(const analysis_t *a, int beats) {
  in_int = a->intensity;
  in_bass = a->bass_rel;
  q_beats += beats;
  q_accent |= a->bass_accent;
  q_section |= a->section;
}

void mover_frame(double dt, unsigned char *g) {
  static float one[W * H], two[W * H];
  float con, mix;
  int i;
  if (!ready) prepare();
  if (dt > 0.1) dt = 0.1;
  since += dt;
  if (q_section && since > 15)           /* a new section, a new picture */
    mover_show(kind + 1 + rand() % (MOVER_N - 1));
  if (q_beats > 0) kick = 1;
  kick *= exp(-dt / 0.18);
  if (q_accent) way = -way;        /* a hit that stands out turns it back */
  q_beats = q_accent = q_section = 0;
  swell += (in_bass * in_int + 0.5 * kick * in_int - swell) *
           (1 - exp(-dt / 0.06));
  sharp += (in_int - sharp) * (1 - exp(-dt / 0.5));
  go += dt * (0.25 + 1.6 * sharp + 3.5 * kick * sharp);
  turn += dt * way * (0.05 + 0.5 * sharp + 1.5 * kick * sharp);
  draw[kind](one);
  if (fade < 1) {
    fade += dt / 1.2;
    if (fade < 1) {
      draw[from](two);
      mix = (float) (fade * fade * (3 - 2 * fade));
      for (i = 0; i < W * H; i++) {
        float p = one[i] < -1 ? -1 : one[i] > 1 ? 1 : one[i];
        float q = two[i] < -1 ? -1 : two[i] > 1 ? 1 : two[i];
        one[i] = q + (p - q) * mix;
      }
    }
  }
  con = 150 + 100 * (float) sharp;       /* louder: harder edges */
  for (i = 0; i < W * H; i++) {
    float v = 118 + con * one[i];
    g[i] = v < 0 ? 0 : v > 255 ? 255 : (unsigned char) v;
  }
}

static double between(double lo, double hi, int (*rnd)(void)) {
  return lo + (hi - lo) * (rnd() % 1000) / 999;
}

void mover_by_hand(mover_auto_t *s) {
  s->on = s->hand = 1;
  s->left = 60;
  s->wait = 0;
}

int mover_auto(mover_auto_t *s, int can, int moment, double dt,
               int (*rnd)(void)) {
  if (s->on) {
    if ((s->left -= dt) > 0) return 1;
    s->on = s->hand = 0;
    s->wait = 0;
  }
  if (s->wait == 0) s->wait = between(180, 360, rnd);
  s->wait -= dt;
  if (s->wait > 0) return 0;
  if (!can) { s->wait = 1e-6; return 0; }        /* due, as soon as it may */
  if (!moment && s->wait > -5) return 0;         /* 5 s for one to come */
  s->on = 1;
  s->left = between(15, 30, rnd);
  return 1;
}

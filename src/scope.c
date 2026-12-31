/* scope.c: draws the sound itself into the picture, the way bomb draws.

   An optional overlay (F4 cycles it, off to start): the live waveform as
   a line across the screen or wrapped round the centre, or the spectrum as
   bars mirrored from the middle or as a ring of spikes.  Like bomb's own
   pens it writes palette indices into the 8-bit frame, not colours: the
   index runs along the shape and advances every frame, so the palette's
   cycling turns it into flowing rainbow bands, and views that keep their
   state in the frame (the rug family) pick it up and melt it. */

#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "analysis.h"

void sound_wave(float *out, int n);
void sdl_message(const char *fmt, ...);

enum { SC_OFF, SC_LINE, SC_CIRCLE, SC_BARS, SC_RING, SC_N };
static const char *names[SC_N] = { "off", "line", "circle", "bars", "ring" };
static int style = SC_OFF;

#define NWAVE 512
#define NBAND 64
static float wave[NWAVE], band[NBAND], held[NBAND];
/* the ring: each band in dB against its own recent level and spread, so
   the highs (often 25 dB below the bass) move as much as the bass does */
static float ring_db[NBAND], ring_held[NBAND], ring_mean[NBAND],
             ring_dev[NBAND], ring_lvl[NBAND];
static int ring_started = 0;
static float raw[NWAVE * 8];            /* ~93 ms of sound */
static float down[NWAVE * 2];           /* averaged down by 4 */
static float idx_acc = 0;
static float peak = 0.05f;              /* the waveform's recent peak, for scale */

static double presence = 0, presence_to = 0, presence_left = 4;

const char *shape_name(int s) { return s >= 0 && s < SC_N ? names[s] : "?"; }
const char *scope_name(void) { return shape_name(style); }

void scope_next(void) {
  style = (style + 1) % SC_N;
  presence_to = 1; presence_left = 12;   /* a chosen shape fades in now */
  sdl_message("sound shape: %s", names[style]);
}

static unsigned char *pb;
static int pstride, idx_base = 0, idx_run = 0;

/* the shape pulses: a beat or a strong hit lights it, and it fades in
   about a third of a second, so between hits the view melts what's left */
static double pulse = 0;
static int blend256 = 0;                /* how far a dot pulls toward its index */

/* and every so often it slowly fades in, stays a while (a faint line
   that the hits light up), then fades away again */

void scope_listen(const analysis_t *a, double dt) {
  if (a->beat) pulse = 1.0;
  else if (a->onset && pulse < 0.6) pulse = 0.6;
  pulse *= exp(-dt / 0.3);
  if ((presence_left -= dt) <= 0) {
    presence_to = presence_to > 0.5 ? 0 : 1;
    presence_left = presence_to > 0.5 ? 6 + rand() % 10     /* in for 6-15 s */
                                      : 8 + rand() % 18;    /* out for 8-25 s */
  }
  presence += (presence_to - presence) * (1 - exp(-dt / 2.0));   /* ~2 s fades */
}

/* how strongly the shape shows right now, 0..1 */
static double amount(void) {
  double hit = pulse > 0.2 ? pulse : 0.2;
  return presence * hit;
}

/* pulls the pixel toward v the short way round the palette, so the shape
   tints the pattern rather than covering it */
static void mix(unsigned char *p, int v) {
  int d = v - *p;
  if (d > 128) d -= 256; else if (d < -128) d += 256;
  v = (*p + ((d * blend256) >> 8)) & 255;
  *p = (unsigned char) (v ? v : 1);
}

/* the next palette index along the shape; thicker on a strong pulse */
static void dot(int x, int y) {
  int v = 1 + ((idx_base + (idx_run++ >> 1)) % 255);   /* never 0 */
  if (x < 0 || y < 0 || x >= 319 || y >= 199) return;
  mix(pb + y * pstride + x, v);
  if (amount() > 0.55) {
    mix(pb + y * pstride + x + 1, v);
    mix(pb + (y + 1) * pstride + x, v);
  }
}

static void line(double x0, double y0, double x1, double y1) {
  double d = fabs(x1 - x0) > fabs(y1 - y0) ? fabs(x1 - x0) : fabs(y1 - y0);
  int i, n = (int) d + 1;
  for (i = 0; i <= n; i++) {
    double t = (double) i / n;
    dot((int) (x0 + (x1 - x0) * t + 0.5), (int) (y0 + (y1 - y0) * t + 0.5));
  }
}

int scope_on(void) { return style != SC_OFF; }
int scope_get(void) { return style; }
void scope_set(int s) {
  if (s < 0 || s >= SC_N) return;
  style = s;
  if (style != SC_OFF) { presence_to = 1; presence_left = 6 + rand() % 10; }
}

/* auto mode, at a musical moment: a new shape that suits what is playing,
   off about a third of the time so it comes and goes */
void scope_auto(const analysis_t *a) {
  double w[SC_N], sum = 0, r;
  int i;
  w[SC_OFF]    = 1.2;
  w[SC_LINE]   = 0.3 + 0.8 * (1 - a->density);          /* sparse: a clear line */
  w[SC_CIRCLE] = 0.3 + 0.6 * a->brightness;
  w[SC_BARS]   = 0.2 + 1.0 * a->density;                 /* busy: the spectrum */
  w[SC_RING]   = 0.2 + 0.8 * a->intensity;
  w[style] *= 0.3;                                       /* rarely the same */
  for (i = 0; i < SC_N; i++) sum += w[i];
  r = (rand() % 10000) / 10000.0 * sum;
  for (i = 0; i < SC_N; i++) if ((r -= w[i]) < 0) break;
  style = i < SC_N ? i : SC_OFF;
  if (style != SC_OFF) { presence_to = 1; presence_left = 6 + rand() % 10; }
}

/* into an 8-bit picture, 320x200 */
void scope_draw(unsigned char *buf, int stride, int heard) {
  int i;
  float m = 0;
  if (style == SC_OFF || !heard || amount() < 0.03) return;
  pb = buf; pstride = stride;
  blend256 = (int) (256 * (0.1 + 0.75 * amount()));
  {
    /* the colours run along the shape, faster for faster music */
    float tempo = (float) analysis_get()->tempo;            /* 0..1 */
    idx_acc += 0.8f + 2.2f * tempo;
    idx_base = (idx_base + (int) idx_acc) % 255;
    idx_acc -= (int) idx_acc;
  }
  idx_run = 0;
  if (style == SC_LINE || style == SC_CIRCLE) {
    /* a longer stretch, averaged down, and eased toward: the line moves
       with the music instead of jittering every frame.  slow music eases
       slowly, fast music quickly */
    float ease = (float) (0.06 + 0.3 * analysis_get()->tempo);
    int trig = 0;
    sound_wave(raw, NWAVE * 8);
    for (i = 0; i < NWAVE * 2; i++)
      down[i] = (raw[4 * i] + raw[4 * i + 1] + raw[4 * i + 2] + raw[4 * i + 3]) / 4;
    /* trigger like an oscilloscope: start at a rising zero crossing, so
       frame after frame the wave lines up and easing keeps its shape */
    for (i = 1; i < NWAVE; i++)
      if (down[i - 1] < 0 && down[i] >= 0) { trig = i; break; }
    for (i = 0; i < NWAVE; i++)
      wave[i] += (down[trig + i] - wave[i]) * ease;
    for (i = 0; i < NWAVE; i++) if (fabs(wave[i]) > m) m = (float) fabs(wave[i]);
    /* scale to the recent peak: quick to grow, slow to shrink */
    peak = m > peak ? m : peak * 0.98f + m * 0.02f;
    if (peak < 0.01f) peak = 0.01f;
  } else {
    analysis_spectrum(band, NBAND);
    for (i = 0; i < NBAND; i++)      /* jump up, fall back gently */
      held[i] = band[i] > held[i] ? band[i] : held[i] * 0.88f + band[i] * 0.12f;
    if (style == SC_RING) {
      int quiet = analysis_get()->level < 1e-3;
      analysis_spectrum_db(ring_db, NBAND);
      for (i = 0; i < NBAND; i++) {
        float x, d;
        if (!ring_started) { ring_mean[i] = ring_db[i]; ring_dev[i] = 6; }
        ring_held[i] = ring_db[i] > ring_held[i] ? ring_db[i]
                     : ring_held[i] - 0.6f;               /* falls ~36 dB/s */
        ring_mean[i] += 0.01f * (ring_db[i] - ring_mean[i]);   /* ~2 s */
        ring_dev[i] += 0.01f * (fabsf(ring_db[i] - ring_mean[i]) - ring_dev[i]);
        d = ring_dev[i] < 3 ? 3 : ring_dev[i];
        x = 0.05f + (ring_held[i] - ring_mean[i]) / (2.5f * d);
        ring_lvl[i] = quiet || x < 0 ? 0 : x > 1 ? 1 : x;
      }
      ring_started = 1;
    }
  }
  switch (style) {
  case SC_LINE: {
    double px0 = 0, py0 = 100;
    for (i = 0; i < 320; i++) {
      double y = 100 - 70 * wave[i * NWAVE / 320] / peak;
      if (i) line(px0, py0, i, y);
      px0 = i; py0 = y;
    }
    break;
  }
  case SC_CIRCLE: {
    double x0 = 0, y0 = 0, xs = 0, ys = 0;
    for (i = 0; i <= 256; i++) {
      double t = 2 * M_PI * i / 256;
      double r = 55 + 35 * wave[(i % 256) * NWAVE / 256] / peak;
      double x = 160 + r * cos(t), y = 100 + r * sin(t) * 0.9;
      if (i) line(x0, y0, x, y); else { xs = x; ys = y; }
      x0 = x; y0 = y;
    }
    line(x0, y0, xs, ys);
    break;
  }
  case SC_BARS:
    /* low notes in the middle, high toward both edges */
    for (i = 0; i < NBAND; i++) {
      double h = 85 * held[i], x = 160 + (i + 0.5) * 160.0 / NBAND;
      line(x, 100 - h, x, 100 + h);
      line(320 - x, 100 - h, 320 - x, 100 + h);
    }
    break;
  case SC_RING:
    for (i = 0; i < 2 * NBAND; i++) {
      int b = i < NBAND ? i : 2 * NBAND - 1 - i;   /* mirrored round */
      double t = 2 * M_PI * i / (2 * NBAND) - M_PI / 2;
      double r0 = 38, r1 = 38 + 105 * ring_lvl[b];
      line(160 + r0 * cos(t), 100 + r0 * sin(t) * 0.9,
           160 + r1 * cos(t), 100 + r1 * sin(t) * 0.9);
    }
    break;
  }
}

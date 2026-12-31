/* see motion.h */
#include <math.h>
#include "motion.h"

#define BREATH_ZOOM 0.18   /* in and out, as warp_zoom */
#define SWAY_ROT 0.35      /* to each side, as warp_rot */
#define BASS_PUSH 0.3      /* added to the zoom, bass at twice its usual */

/* a breath is 4, 8 or 16 beats: whichever takes 3.6 to 7.2 s, kept until
   it is well outside that, so a tempo near a boundary doesn't flip */
static double breath_secs(motion_t *m, double tempo) {
  double beat = 60 / (tempo > 0 ? 60 + 120 * tempo : 90);
  double s = m->beats * beat;
  if (s < 3.3 || s > 7.8)
    for (m->beats = 4, s = 4 * beat; s < 3.6; s *= 2) m->beats *= 2;
  return s;
}

void motion_step(motion_t *m, const analysis_t *a, double still, double dt) {
  double rate = 1 / breath_secs(m, a->tempo), wide, push;
  if (m->rate <= 0) m->rate = rate;
  m->rate += (rate - m->rate) * (1 - exp(-dt / 1.0));
  m->phase = fmod(m->phase + m->rate * dt, 2);
  m->sway = fmod(m->sway + (1 - m->back) * m->rate * dt + 2, 2);   /* two breaths */
  wide = a->high_att > 0.5 ? 1 + 2.4 * (a->high_att - 0.5) : 1;
  if (m->wide <= 0) m->wide = wide;
  m->wide += (wide - m->wide) * (1 - exp(-dt / 0.3));
  push = a->bass_rel > 0.5 ? 2 * (a->bass_rel - 0.5) : 0;
  m->zoom = (1 - still) * (BREATH_ZOOM * sin(2 * M_PI * m->phase) + BASS_PUSH * push);
  m->rot = (1 - still) * SWAY_ROT * m->wide * sin(M_PI * m->sway);
}

#define VIEW_BREATH 0.055  /* the picture's scale: this much either way */
#define VIEW_SWAY 1.5      /* degrees to each side; treble up to doubles it */
#define VIEW_THUMP 0.02    /* a little closer on the bass */

void motion_view(motion_t *m, const analysis_t *a, double how_far, double dt) {
  double wide = a->high_att > 0.5 ? 2 * a->high_att : 1, sway, cover, thump;
  if (m->reach <= 0) m->reach = wide;
  m->reach += (wide - m->reach) * (1 - exp(-dt / 2.0));
  m->depth += (how_far - m->depth) * (1 - exp(-dt / 1.2));
  if (how_far <= 0 && m->depth < 0.002) m->depth = 0;
  sway = VIEW_SWAY * m->reach * m->depth;
  /* big enough for the furthest turn, not just this one: the scale would
     bob with each sway */
  cover = cos(sway * M_PI / 180) + 1.6 * sin(sway * M_PI / 180);
  thump = a->bass_att > 0.5 ? 2 * (a->bass_att - 0.5) : 0;
  thump += (a->swell - thump) * a->beatless;     /* no beat: on the notes */
  m->view_turn = sway * sin(M_PI * m->sway);
  m->view_zoom = cover * (1 + m->depth * (VIEW_BREATH * (1 + sin(2 * M_PI * m->phase)) +
                                          VIEW_THUMP * thump));
}

int motion_auto(motion_auto_t *s, int on, double calm, int strong, int phrase,
                double dt, int (*rnd)(void)) {
  if (s->hold <= 0 || on != s->on) {        /* the start, or someone changed it */
    double r = (rnd() % 1000) / 1000.0;
    s->on = on;
    s->t = 0;
    s->hold = on ? (20 + 15 * r) * (0.85 + 0.45 * calm)
                 : (25 + 20 * r) * (1.3 - 0.5 * calm);
  }
  s->t += dt;
  /* a strong moment may bring it a little early; without beats, it doesn't
     wait for ever */
  if ((strong && s->t > 0.75 * s->hold) || (phrase && s->t > s->hold) ||
      s->t > s->hold + 20) return !on;
  return on;
}

#define FLIP_KICK 1.5      /* how much faster at first */

int flips_step(flips_t *f, int hit, double calm, const double can[FLIP_N],
               double dt, int (*rnd)(void)) {
  int i, k = -1;
  double sum = 0, r;
  for (i = 0; i < FLIP_N; i++) if (!f->dir[i]) f->way[i] = f->dir[i] = 1;
  if (f->wait > 0) f->wait -= dt;
  if (hit && f->wait <= 0) {
    for (i = 0; i < FLIP_N; i++) sum += can[i];
    /* they take turns, if more than one shows */
    if (f->last && sum > can[f->last - 1]) sum -= can[f->last - 1];
    else f->last = 0;
    r = (rnd() % 1000) / 1000.0 * sum;
    for (i = 0; i < FLIP_N && sum > 0; i++) {
      if (can[i] <= 0 || f->last == i + 1) continue;
      k = i;                           /* the last of them, if rounding runs over */
      if ((r -= can[i]) < 0) break;
    }
    if (k >= 0) {
      f->dir[k] = -f->dir[k];
      f->kick[k] = 1;
      f->wait = 2 + 4 * calm;
      f->last = k + 1;
    }
  }
  for (i = 0; i < FLIP_N; i++) {
    double to = f->dir[i] * (1 + FLIP_KICK * f->kick[i]);
    f->way[i] += (to - f->way[i]) * (1 - exp(-dt / 0.2));
    f->kick[i] *= exp(-dt / 0.7);
    if (f->kick[i] < 0.01 && fabs(f->way[i] - f->dir[i]) < 0.02) {
      f->kick[i] = 0;
      f->way[i] = f->dir[i];
    }
  }
  return k;
}

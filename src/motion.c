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
  wide = a->high_att > 0.5 ? 1 + 2.4 * (a->high_att - 0.5) : 1;
  if (m->wide <= 0) m->wide = wide;
  m->wide += (wide - m->wide) * (1 - exp(-dt / 0.3));
  push = a->bass_rel > 0.5 ? 2 * (a->bass_rel - 0.5) : 0;
  m->zoom = (1 - still) * (BREATH_ZOOM * sin(2 * M_PI * m->phase) + BASS_PUSH * push);
  m->rot = (1 - still) * SWAY_ROT * m->wide * sin(M_PI * m->phase);
}

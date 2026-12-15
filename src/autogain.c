/* autogain.c: see autogain.h */
#include <math.h>
#include "autogain.h"

void autogain_init(autogain_t *g) {
  g->off = 0;
  g->started = 0;
  g->follower = AG_TARGET_DB;
  g->gain_db = 0.0;
}

double autogain_db(const autogain_t *g) { return g->off ? 0.0 : g->gain_db; }

double autogain_block(autogain_t *g, const short *in, int n, short *out) {
  double ms = 0, db, applied, mul;
  int i;
  if (n <= 0) return autogain_db(g);
  if (g->off) {
    for (i = 0; i < n; i++) out[i] = in[i];
    return 0.0;
  }
  for (i = 0; i < n; i++) ms += (double) in[i] * in[i];
  ms /= (double) n * 32768.0 * 32768.0;
  db = ms > 1e-14 ? 10.0 * log10(ms) : -140.0;
  if (db >= AG_SILENCE_DB) {
    if (!g->started) { g->follower = db; g->started = 1; }
    else {
      double tau = db - g->follower > AG_RISE_DB ? AG_FAST_SECS
                                                  : AG_SLOW_SECS;
      g->follower += (db - g->follower) * (1.0 - exp(-n / AG_RATE / tau));
    }
    g->gain_db = AG_FRACTION * (AG_TARGET_DB - g->follower);
    if (g->gain_db < AG_MIN_DB) g->gain_db = AG_MIN_DB;
    if (g->gain_db > AG_MAX_DB) g->gain_db = AG_MAX_DB;
    applied = g->gain_db;
  } else {
    applied = g->gain_db < 0.0 ? g->gain_db : 0.0;   /* held, never boosts */
  }
  mul = pow(10.0, applied / 20.0);
  for (i = 0; i < n; i++) {
    double v = in[i] * mul;
    out[i] = (short) (v > 32767.0 ? 32767 : v < -32768.0 ? -32768 : floor(v + 0.5));
  }
  return applied;
}

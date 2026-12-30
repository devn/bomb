/* see steady.h */
#include "steady.h"

static double woke = 0, expected = 0;    /* work, of the frame that is on */
static double work[2] = { 0, 0 };        /* from waking to the picture, by kind */
static int kind = 0;

/* a period after the last picture was meant to go out: if it was late, that
   is won back here */
double steady_wait(int heavy, double now, double period) {
  double due = woke + expected + period, w;
  kind = !!heavy;
  expected = work[kind];
  w = due - expected - now;
  return w < 0 ? 0 : w > period ? period : w;
}

void steady_woke(double now) { woke = now; }
void steady_kind(int heavy) { kind = !!heavy; }

void steady_shown(double now) {
  double t = now - woke;
  if (t > 0.05) t = 0.05;                /* a stall says little of the next */
  work[kind] += (t - work[kind]) * 0.15;
}

/* see steady.h */
#include "steady.h"

static double woke = 0, due = 0;         /* when the picture is meant to go out */
static double work[2] = { 0, 0 };        /* from waking to the picture, by kind */
static int kind = 0;

/* a period after the last picture was meant to go out: if it was late, or
   the sleep took too long, that is won back here.  if there isn't the time
   for that, the beat goes on from the soonest it can be ready */
double steady_wait(int heavy, double now, double period) {
  double soonest;
  kind = !!heavy;
  soonest = now + work[kind];
  due += period;
  if (due < soonest || due > soonest + period) due = soonest;
  return due - soonest;
}

void steady_woke(double now) { woke = now; }
void steady_kind(int heavy) { kind = !!heavy; }

void steady_shown(double now) {
  double t = now - woke;
  if (t > 0.05) t = 0.05;                /* a stall says little of the next */
  work[kind] += (t - work[kind]) * 0.15;
}

double steady_rate(int hz, double goal) {
  int every = 1;
  if (hz <= 0 || goal <= 0) return goal;
  while ((double) hz / every > goal * 1.1) every++;
  /* a hair slower than the display, so that pictures never queue up behind
     each other, which would make them late */
  return 0.999 * hz / every;
}

/* see fade.h */
#include <math.h>
#include "fade.h"

/* bomb's fades close an eighth of the gap this many times a second: the
   rate bomb drew at when they were tuned */
#define EIGHTHS 77.0
#define LONGEST 0.1          /* after a hitch, go on as if it were this long */

double fade_share(double secs) {
  if (secs <= 0) return 0;
  if (secs > LONGEST) secs = LONGEST;
  return 1 - pow(7 / 8.0, secs * EIGHTHS);
}

int fade_part(int diff, double share) {
  return diff < 0 ? (int) floor(diff * share) : (int) ceil(diff * share);
}

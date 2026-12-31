/* see chance.h */
#include <stdlib.h>
#include "chance.h"

void chance_seed(unsigned seed) {
  srandom(seed);
  /* by way of random(), since rand() starts out nearly the same for two
     seeds a second apart */
  srand((unsigned) random());
}

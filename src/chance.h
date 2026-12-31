/* chance.h -- the start of bomb's random numbers.

   Some of bomb draws them from random() and some from rand().  On macOS
   those are two separate generators, so both have to be started. */
#ifndef CHANCE_H
#define CHANCE_H
void chance_seed(unsigned seed);
#endif

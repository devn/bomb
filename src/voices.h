/* three voices picked out of the mix for the brushes (brush.h): the kick,
   the hi-hat, and the tune, followed as one gliding line */
#ifndef VOICES_H
#define VOICES_H

typedef struct {
  double kick, hat;          /* a hit just now, 0..1 how strong; 0 = none */
  int hits;                  /* counts up with each kick and hat */
  int on;                    /* the tune is there */
  double note;               /* its pitch in semitones (60 = middle C), gliding */
  double level;              /* its loudness against its recent loudest, 0..1 */
  int strokes;               /* counts up as each new stroke of it starts */
} voices_t;

void voices_reset(void);
/* one hop of dt seconds, as n bins hz wide.  mag: the spectrum of a short
   window, as log(1 + size); rise: how much its drums-only part just rose */
void voices_drums(const float *mag, const float *rise, int n, double hz, double dt);
/* power: the spectrum of a longer window, n bins, hz wide.  quiet: the music
   has stopped */
void voices_tune(const float *re, const float *im, int n, double hz, int quiet, double dt);
const voices_t *voices_get(void);
void voices_clear_events(void);

#endif

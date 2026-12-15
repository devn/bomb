/* autogain.h: a slow, partial gain on the sound input, so bomb reacts
   evenly when the playback volume is turned down.  Pure state and
   arithmetic (no SDL), called a block at a time. */
#ifndef AUTOGAIN_H
#define AUTOGAIN_H

#define AG_RATE 44100.0
#define AG_TARGET_DB -20.0      /* the level the correction aims at */
#define AG_FRACTION 0.75        /* of the distance to it that is corrected */
#define AG_MIN_DB -12.0
#define AG_MAX_DB 30.0
#define AG_SLOW_SECS 15.0       /* the level follower's time constant */
#define AG_FAST_SECS 3.0        /* ... while the level rises quickly */
#define AG_RISE_DB 10.0         /* "quickly": this far above the follower */
#define AG_SILENCE_DB -70.0     /* below this raw level nothing is followed */

typedef struct {
  int off;                /* 1: pass the input through untouched */
  int started;            /* the follower has a level */
  double follower;        /* the input's RMS level, dBFS, slowly followed */
  double gain_db;         /* the correction held now, dB */
} autogain_t;

void autogain_init(autogain_t *g);
/* corrects n samples (in and out may be the same array); returns the gain
   applied in dB.  Below AG_SILENCE_DB the state is held and the gain
   applied is never above 0, so silence is never lifted into view. */
double autogain_block(autogain_t *g, const short *in, int n, short *out);
double autogain_db(const autogain_t *g);   /* the correction held, dB */

#endif

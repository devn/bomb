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
#define AG_SILENCE_DB -60.0     /* below this raw level nothing is followed
                                   (the analysis' own rest line) ... */
#define AG_RESUME_DB -57.0      /* ... until the level is back above this */
#define AG_SLEW_DBPS 60.0       /* the applied gain moves this fast at most */
#define AG_KEEP_SECS 3.0        /* a boost outlasts the gaps between soft notes */
#define AG_NOTHING_DB -90.0     /* below this there is nothing to boost */
#define AG_RESEED_SECS 1.0      /* a hold this long: follow a much louder
                                   level afresh; after AG_KEEP_SECS, any */

typedef struct {
  int off;                /* 1: pass the input through untouched */
  int started;            /* the follower has a level */
  double follower;        /* the input's RMS level, dBFS, slowly followed */
  double gain_db;         /* the correction wanted now, dB (held in silence) */
  double applied;         /* the correction in use, dB: slewed toward it */
  int held;               /* in a hold: below AG_SILENCE_DB, not resumed */
  double held_secs;       /* how long this hold has lasted */
} autogain_t;

void autogain_init(autogain_t *g);
/* corrects n samples (in and out may be the same array); returns the gain
   applied in dB.  In a hold (see AG_SILENCE_DB) the state is kept and the
   gain aimed at is never above 0 after AG_KEEP_SECS, so silence is never
   lifted into view.
   Noise above that level is followed like music: a noisy microphone in a
   quiet room (say -52 dBFS) is lifted enough for bomb to move to it, which
   -noautogain avoids.  The gain applied moves toward its aim at most
   AG_SLEW_DBPS. */
double autogain_block(autogain_t *g, const short *in, int n, short *out);
double autogain_db(const autogain_t *g);   /* the correction applied, dB */

#endif

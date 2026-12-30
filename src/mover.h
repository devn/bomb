/* pictures that move with the music: drawn live, bright on dark, for the
   image modes and the garden to grow through, as the camera's are */
#ifndef MOVER_H
#define MOVER_H
#include "analysis.h"

#define MOVER_W 320
#define MOVER_H_ 200
#define MOVER_N 7
extern const char *mover_name[MOVER_N];

/* shows a kind, 0 .. MOVER_N - 1; the last one fades into it */
void mover_show(int kind);
int  mover_kind(void);
/* starts afresh with a kind: no fade, and what was heard before is forgotten */
void mover_start(int kind);
/* what the music does now; beats: how many came since the last call */
void mover_listen(const analysis_t *a, int beats);
/* the picture, MOVER_W x MOVER_H_, dt seconds after the last */
void mover_frame(double dt, unsigned char *g);

/* auto mode: one comes after 3-6 minutes, at a musical moment, for 15-30 s:
   a guest, so that the plain views keep the stage.
   can: it may start now.  returns whether one is on */
typedef struct { double wait, left; int on, hand; } mover_auto_t;
void mover_by_hand(mover_auto_t *s);    /* the performer's: it gets a minute */
int mover_auto(mover_auto_t *s, int can, int moment, double dt,
               int (*rnd)(void));

#endif

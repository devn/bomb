/* the liquid warp's character: which way each part of the picture is pulled.
   every spell gets a new one, and it keeps drifting, so liquid doesn't look
   the same each time */
#ifndef LIQUID_H
#define LIQUID_H

/* crossed waves, rings spreading from a point, whirlpools */
enum { LIQ_WAVES, LIQ_RINGS, LIQ_POOLS, LIQ_N };
#define LIQ_EDDIES 3

typedef struct {
  double w[LIQ_N];     /* how much of each shape */
  double size;         /* of the ripples, 1 = as usual */
  double ang;          /* the waves' direction, radians */
  double cross;        /* the second wave against the first, 0..1 */
  double cx, cy;       /* the rings' and pools' middle */
  double speed;
} liquid_look_t;

typedef struct {
  liquid_look_t is, to;        /* now, and where it glides to */
  int shape;                   /* 1 + the main one; 0 = never picked: the
                                  plain crossed waves */
  double clock;                /* the ripples' own time, s */
  double age, hold;            /* s in this look, and how long it lasts */
  double way;                  /* 1, or -1 when a flip turned it round */
  double ca, sa, size, mx, my; /* worked out each step, for liquid_at */
  double ex[LIQ_EDDIES], ey[LIQ_EDDIES];
} liquid_t;

extern liquid_t liquid_now;      /* the one on screen */

/* a new look, not the same shape as the last; at once, or gliding there.
   calm 0..1: broader and slower */
void liquid_new(liquid_t *l, int glide, double calm, int (*rnd)(void));
/* one frame.  showing: a long spell moves on to a new look by itself.
   tempo is analysis_t's; way: 1 .. -1, which way it travels */
void liquid_step(liquid_t *l, int showing, double tempo, double calm, double way,
                 double dt, int (*rnd)(void));
/* the pull at x, y (from the middle, in 320ths of the width), about -1..1
   each way */
void liquid_at(const liquid_t *l, double x, double y, double *dx, double *dy);

#endif

/* two effects on the finished picture, over any view: mirrors (^K) fold it
   into a kaleidoscope, and the tunnel (^L) lets copies of it rush outward,
   or fall away inward.  no screen code here: sdl.c draws these meshes */
#ifndef FX_H
#define FX_H
#include "analysis.h"

/* a corner of a triangle: where on the window (320x200 units), what of the
   picture (0..1), how solid, how bright */
typedef struct { float x, y, u, v, alpha, shade; } fx_vertex_t;

#define FX_MAX_FOLDS 12
#define FX_MIRROR_VERTS (FX_MAX_FOLDS * 2 * 3)
#define FX_NX 48
#define FX_NY 30
#define FX_GRID_VERTS ((FX_NX + 1) * (FX_NY + 1))
#define FX_GRID_INDICES (FX_NX * FX_NY * 6)
#define FX_FAINT 0.3           /* how solid the tunnel is over the picture */
#define FX_STEP 0.4054651      /* ln 1.5: each copy is half as big again */

typedef struct {
  /* what is asked for */
  int folds;                   /* 0 = no mirrors */
  int tunnel;                  /* 0 = none, 1 = outward, -1 = inward */
  /* eased, for drawing */
  double mirrors_open, tunnel_open;      /* 0..1 */
  int now, was;                /* folds on screen; and before a change */
  double turned;               /* 0..1 from was to now */
  double spin, look, zoom;     /* the slices' turn; where they look; how close */
  double depth, angle;         /* the past copy: ln of its size, and its turn */
  double out;                  /* 1 = outward .. 0 = inward */
  double twist, speed, drift, live;
} fx_t;

/* one frame.  way: 1, or -1 when a bass hit has turned things round.
   dark: the performer has faded to black, so let go of old copies */
void fx_step(fx_t *f, const analysis_t *a, double way, int dark, double dt);
/* the past copy has gone a whole step: keep this frame as the new one, then
   call fx_kept */
int  fx_keep(const fx_t *f);
void fx_kept(fx_t *f);

/* the slices, as triangles; returns how many corners */
int  fx_mirrors(const fx_t *f, int folds, fx_vertex_t *v);
/* the past copy, and the live picture in the middle of it */
void fx_past(const fx_t *f, fx_vertex_t *v);
void fx_live(const fx_t *f, fx_vertex_t *v);
void fx_grid_indices(int *ix);

/* auto mode: each comes now and then, at a musical moment, for a while */
typedef struct { double wait, left; int on, hand; } fx_auto_t;
void fx_by_hand(fx_auto_t *s);           /* the performer's: it gets a minute */
void fx_begin(fx_auto_t *s, int (*rnd)(void));     /* starts it now */
int  fx_auto(fx_auto_t *s, int can, int moment, double dt, int (*rnd)(void));
int  fx_pick_folds(const analysis_t *a, int (*rnd)(void));
int  fx_next_folds(int folds);           /* 0 3 4 5 6 8 0 */

#endif

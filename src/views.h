/* views.h: bomb's views, and what the rest of bomb needs to know of each.
   to add one: its number in bomb.h, its step below, its row in views.c */
#ifndef VIEWS_H
#define VIEWS_H
#include "defs.h"

/* how its board covers the screen */
enum { L_FULL, L_TILE, L_MIRROR2, L_MIRROR4, L_QUAD };

/* how a word, the camera or a moving picture gets into it */
enum {
  LIVE_PRESS,       /* pressed into its board, on beats; one that moves, always */
  LIVE_BEATS,       /* the same, but only ever on beats */
  LIVE_RD,          /* it reads board2 as its image */
  LIVE_NOISE,       /* through static's noise */
  LIVE_SLOTS,       /* it uses the glyph slots itself */
  LIVE_SELF,        /* it looks at the picture itself (glyph_live) */
  LIVE_STEADY       /* pressed in a little all the time */
};

/* the boards its step uses */
#define B_1    1    /* board */
#define B_2    2    /* board2 */
#define B_3    4    /* board3 */
#define B_ALL  7

#define V_HIDDEN      0x001   /* can run underneath another: all its state is
                                 in the boards and its frame, or its own */
#define V_FAVORITE    0x002   /* auto mode picks it more often */
#define V_F2          0x004   /* F2 goes through these.  -rule masks never
                                 leave them out of breeding and cuts */
#define V_FINE        0x008   /* draws its own iris_w x iris_h picture */
#define V_TRAVELS     0x010   /* moves some way, which bass hits turn round */
#define V_KALEIDO     0x020   /* mirrored already, so auto mode adds none */
#define V_DRAWS_SOUND 0x040   /* has the pen in it, so auto mode adds none */
#define V_EVERY_FRAME 0x080   /* steps each frame, not organ_rate a second */
#define V_THIN_TRAILS 0x100   /* fine detail, which long warp trails blur */
#define V_FROM_FB     0x200   /* grows from the picture itself, marks and all */
#define V_NO_MARKS    0x400   /* the sound's marks aren't pressed into it */
#define V_LOSES_PICS  0x800   /* a moving picture hardly shows in it */
#define V_OWN_BOARD2 0x1000   /* board2 is its state, or fills its board */
#define V_SPECKS     0x2000   /* takes the sound's specks of heat */
#define V_LOSES_CAM  0x4000   /* a person at the camera can't be made out */
#define V_LOSES_WORDS 0x8000  /* a word can't be read */

typedef struct {
  const char *name;           /* in patches, bomb-tune.txt and the logs */
  void (*step)(int frame, rule_t *p, image8_t *fb);
  int sym;                    /* sym_xxx: how its board is laid out */
  int layout, boards, live, flags;
  /* takes a picture its own way; 0 = pressed into the board (glyphs.c) */
  void (*imprint)(const unsigned char *img, int w, int h, double strength);
} view_t;

extern const view_t views[];            /* nrules of them, by number */
const view_t *view_of(int rule);        /* a plain one, without a step, if
                                           there is no such number */
int view_is(int rule, int flag);        /* 1 or 0 */
int view_mask(int flag);                /* the views with it, as a mask */
int view_index(const char *name);       /* -1 if unknown */
int view_f2(int rule);                  /* the next one F2 shows */

void step_rule_rug(int frame, rule_t *p, image8_t *fb);
void step_rule_rug2(int frame, rule_t *p, image8_t *fb);
void step_rule_rug3(int frame, rule_t *p, image8_t *fb);
void step_rule_static(int frame, rule_t *p, image8_t *fb);
void step_rule_rotorug(int frame, rule_t *p, image8_t *fb);
void step_rule_acidlife1(int frame, rule_t *p, image8_t *fb);
void step_rule_acidlife2(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_anneal(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_anneal2(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_rug(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_brain(int frame, rule_t *p, image8_t *fb);
void step_rule_shade(int frame, rule_t *p, image8_t *fb);
void step_rule_wave(int frame, rule_t *p, image8_t *fb);
void step_rule_quad(int frame, rule_t *p, image8_t *fb);
void fuse_next_picture(rule_t *p);        /* fuse.c, for bomb.c */
int fuse_due(double now, int beats);
void step_rule_rug_image(int frame, rule_t *p, image8_t *fb);
void step_rule_slip(int frame, rule_t *p, image8_t *fb);
void step_rule_fuse(int frame, rule_t *p, image8_t *fb);
void step_rule_iris(int frame, rule_t *p, image8_t *fb);
void step_rule_garden(int frame, rule_t *p, image8_t *fb);
void step_rule_ribbons(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_multi(int frame, rule_t *p, image8_t *fb);
void step_rule_rd(int frame, rule_t *p, image8_t *fb);
void step_rule_rd2(int frame, rule_t *p, image8_t *fb);

/* settings a few of them share with the rest of bomb */
extern double static_energy;              /* static.c */
extern double spinner_time;               /* rotor.c */
extern int smooth_checkers;               /* rd.c */
extern int tiles_ready;                   /* fuse.c */
#endif

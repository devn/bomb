/* sound_dest.h: what a patch's results do to bomb */
#ifndef SOUND_DEST_H
#define SOUND_DEST_H
#include "patch.h"

void sound_dest_reset(void);
void sound_dest_set_input(int present);
void sound_dest_apply(const patch_out_t *o, double dt);
int  sound_dest_replay(int boards);       /* again, into a hidden view */
void sound_dest_replay_clear(void);
void sound_palette_filter(const int *in, int *out);
int  sound_imprint_due(int mode, int beat_changed, unsigned ms_since_last);

/* the warp layer */
extern double warp_zoom, warp_rot, warp_amt, warp_echo;
extern double sound_cycle_way;            /* 1 or -1: the palette's cycling */
extern double sound_travel_way;           /* the way the pattern travels */
extern double dest_vivid;                 /* 0 = soft colors .. 1 = vivid */
extern int sound_hit_frame;               /* something landed this frame */
extern int sound_splash_count;            /* for -tune's status */
#endif

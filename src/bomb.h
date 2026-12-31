/*
    bomb - automatic interactive visual stimulation
    Copyright (C) 1994  Scott Draves <spot@cs.cmu.edu>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
*/

#ifndef BOMB_H
#define BOMB_H
#include "defs.h"
#include "breed.h"
#include "pace.h"

static char *bomb_h_id = "@(#) $Id: bomb.h,v 1.1.1.1 2002/12/08 20:49:40 spotspot Exp $";

#ifdef __cplusplus
extern "C" {
#endif


#define rule_rug            0
#define rule_rug2           1
#define rule_static         2
#define rule_rotorug        3
#define rule_acidlife1      4
#define rule_acidlife2      5
#define rule_rug_anneal     6
#define rule_rug_anneal2    7
#define rule_rug_rug        8
#define rule_rug_brain      9
#define rule_shade         10
#define rule_wave          11
#define rule_rug_image     12
#define rule_slip          13
#define rule_fuse          14
#define rule_rug_multi     15
#define rule_rd            16
#define rule_rd2           17
#define rule_quad          18
#define rule_rug3          19
#define nrules             23   /* random picks include iris, the garden and ribbons */
#define rule_iris          20
#define rule_garden        21
#define rule_ribbons       22

#define cmap_mono   0
#define cmap_mono4  1
#define cmap_loop   2
#define cmap_path   3
#define cmap_heat   4
#define cmap_plain  5
#define cmap_split  6
#define cmap_noise  7
#define cmap_black  8
#define cmap_ramp   9

#define fill_hramp  0
#define fill_vramp  1
#define fill_grid   2
#define fill_noise  3
#define fill_vnoise 4    /* vert sym */
#define fill_sparse 5    /* each bit 1/(2^4) */
#define nfills      6

void bomb_work();
void bomb_init();

void bomb_clear(int);    /* fill_xxx */
void bomb_pulse();
void bomb_pulse_driver();

void bomb_set_rule(int);    /* rule_xxx */
void bomb_set_mask(int);
void bomb_set_speed(int);
void bomb_set_pen_size(int);
void bomb_set_drift(int);
void bomb_set_drift_speed(int);
void bomb_set_color(int);
void bomb_set_flame(int);
void bomb_set_brain(int);
void bomb_set_brain_shift(int);
void bomb_set_color_type(int);  /* cmap_xxx */
void bomb_set_randomized_underflow(int);
void bomb_set_cycle_background(int);
void bomb_set_remap_colors(int);


/* bomb.c, for the rest of bomb */
extern cmap_t cmap;                       /* the palette's settings */
extern double fps;
extern int frame;
extern double timer;                      /* counts down to auto mode's next change */
extern int auto_mode, self_play_enabled;
extern int rule_lock, rule_mask;          /* which views auto mode may pick */
extern int scramble;
extern int bomb_section_count;            /* sections of the music so far */
int rule_symmetry(int rule);              /* sym_xxx */
int bomb_black(void);                     /* the performer faded to black */
void sound_section_change(void);

/* its palette */
void pulse_cmap_white();
void pulse_cmap_rotate();
void pulse_cmap_soft(double strength);
void bomb_white_pulse(double strength);   /* palette places 1 .. 29 */
void bomb_new_palette(void);
int bomb_cmap_rest(int i);                /* how white place i is with no pulse, 0..255 */

/* its looks: on screen now, and before; and bred ones */
void bomb_current_look(look_t *l);
void bomb_look_ago(double secs, look_t *out);
extern int look_bred;                     /* a bred look is on screen */
extern int breed_pending;                 /* F8: breed at the next safe point */
int bomb_breed_held(int hold_view);

/* two views at once */
extern int chimera_on, symbiote_on;
extern double symbiote_ms;                /* its average cost per frame */
int bomb_symbiote_view(void);             /* the hidden one, or -1 */
const unsigned char *symbiote_reveal(double *alpha);

/* cuts between views (F10) */
extern int rot_active;
void bomb_cut_toggle(void);
void bomb_cut_label(char *buf, int n, int vote);
void bomb_rot_disliked(int view);
extern void (*rot_test_hook)(void);       /* headless checks: at the safe point */

/* how long a view stays (pace.c) */
extern pace_state_t pace_st;
extern int pace_jump;                     /* the loudness jumped this frame */
int pace_glyph_turn(int what);            /* may it start now? */
void pace_glyph_shown(int what);

#ifdef __cplusplus
}
#endif

#endif

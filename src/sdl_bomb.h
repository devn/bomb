/*
    bomb - shared declarations for the SDL version (sdl.c, sdl_audio.c,
    camera_*.c).  This program is free software, covered by the
    GPL version 2 or later; see COPYING.txt.
*/

#ifndef SDL_BOMB_H
#define SDL_BOMB_H
#include "fx.h"
#include "patch.h"

/* sdl.c */
void sdl_message(const char *fmt, ...);   /* show a short note on screen */
int sdl_message_no_likes(void);
void sdl_push_key(int k);                 /* as if it were typed */
extern int sdl_quiet;                     /* -perform, F9: no notes */
extern int sdl_smooth;                    /* F5; -pixels starts with it off */
extern int sdl_sync;                      /* -nosync */
extern double sdl_blend_secs;             /* -blend: average length; 0 = cut */
extern double sdl_blend_next;             /* the next melt's length, times this */
double sdl_melt_clear_secs(void);         /* since the last melt */

/* sdl_audio.c: audio input and analysis */
extern int sound_gain;                    /* up/down arrows */
extern int sound_autogain_on;             /* -noautogain clears it */
double sound_autogain_db(void);           /* the auto-gain now, dB */
extern int sound_level, max_power, min_power;
#define BAND_BASS 0
#define BAND_MID  1
#define BAND_HIGH 2
extern int band_level[3];                 /* 0..99, adaptive */
const char *sound_patch_name(void);       /* ^B */
void sound_start_listen(void);
void sound_start_bands(void);
void sound_start_classic(void);
void sound_start_default(void);           /* once the input is open */
void sound_input_removed(unsigned id);    /* SDL: this device is gone */
int sound_load_patch_file(const char *path);
int patch_change_active(void);
int patch_imprint_mode(void);
extern int patch_speed_active, patch_speed_value;
extern double tempo_bpm;                  /* 0 if unknown */
/* the tempo in use: tapped, else BTrack's, else aubio's, else bomb's own
   from the kicks; 0 if unknown */
double tempo_now(void);
const char *warp_name(int style);         /* "?" if there is no such one */
extern int tempo_from_taps;               /* tempo was tapped (^T) */
extern int sdl_beat_count;                /* +1 per beat, heard or tapped */
void sound_cycle_patch(void);
void sdl_tap_tempo(void);
void sdl_sound_frame(int frame);          /* once per frame */

extern int grid_beat_count;               /* beats on the tracked grid */
extern int sdl_note_glow;                 /* frames left to show a note in ^F */
extern patch_t *sound_patch;              /* the one in use */
void sound_wave(float *out, int n);       /* the live waveform */
double sound_view_rate(int view);         /* the patch's steps per second */
double sound_bass_now(void);

/* sdl_audio.c: parts of a look */
const char *warp_style_name(void);        /* F3 */
int warp_style_get(void);
void warp_style_set(int s);
void warp_style_next(void);
int motion_get(void);                     /* F12 */
void motion_set(int on);                  /* -1: as it is */
void motion_toggle(void);
extern double sound_view_zoom, sound_view_turn;   /* where it is now */
int vivid_get(void);                      /* ^V */
void vivid_set(int on);
void vivid_toggle(void);
void vivid_pick(void);
extern fx_t picture_fx;                   /* mirrors and tunnel; sdl.c draws them */
extern int fx_auto_on;                    /* -noautoeffects */
int mirrors_get(void);                    /* ^K */
void mirrors_next(void);
int tunnel_get(void);                     /* ^L */
void tunnel_next(void);
void effects_set(int folds, int tunnel);  /* -1, -2: as it is */

/* camera_mac.m / camera_none.c: platform camera capture */
int camera_open(const char *match, char *name, int name_len,
                char *err, int err_len);
int camera_grab(unsigned char *gray, int w, int h);  /* 1 if new frame */
int camera_failed(char *err, int err_len);
extern int sound_sens;
void sound_adjust_sens(int delta); /* 1 if starting failed later */
void camera_close(void);

double sdl_frame_rate(double goal);   /* near goal, but even on this display */
void sdl_display_info(int *hz, int *w, int *h);
double sdl_now(void);           /* seconds, on a clock that only goes up */

#endif

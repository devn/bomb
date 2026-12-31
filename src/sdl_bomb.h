/*
    bomb - shared declarations for the SDL version (sdl.c, sdl_audio.c,
    glyphs.c, camera_*.c).  This program is free software, covered by the
    GPL version 2 or later; see COPYING.txt.
*/

#ifndef SDL_BOMB_H
#define SDL_BOMB_H

/* sdl.c */
void sdl_message(const char *fmt, ...);   /* show a short note on screen */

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
int bomb_black(void);                     /* the performer faded to black */
void sound_input_removed(unsigned id);    /* SDL: this device is gone */
int sound_load_patch_file(const char *path);
int analysis_has_aubio(void);
int patch_change_active(void);
int patch_imprint_mode(void);
extern int patch_speed_active, patch_speed_value;
extern double tempo_bpm;                  /* 0 if unknown */
/* the tempo in use: tapped, else BTrack's, else aubio's, else bomb's own
   from the kicks; 0 if unknown */
double tempo_now(void);
const char *warp_name(int style);         /* "?" if there is no such one */
const char *shape_name(int shape);
extern int tempo_from_taps;               /* tempo was tapped (^T) */
extern int sdl_beat_count;                /* +1 per beat, heard or tapped */
void sound_cycle_patch(void);
void glyph_imprint(double strength);
/* blends an 8-bit picture (sw x sh, contiguous) into the current view */
void glyph_imprint_from(const unsigned char *src, int sw, int sh,
                        double strength);
void sound_section_change(void);
void sound_palette_filter(const int *in, int *out);
int sound_imprint_due(int mode, int beat_changed, unsigned ms_since_last);
void sdl_tap_tempo(void);
void sdl_sound_frame(int frame);          /* once per frame */

/* glyphs.c: live camera and typed words as glyph images */
extern int camera_active;
extern int word_active;                   /* a typed word is the glyph */
extern char *sdl_camera_device;           /* -camera: substring of name */
void glyph_toggle_camera(void);
void glyph_set_word(const char *text);
void glyph_frame(int frame);              /* once per frame */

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

/*
    bomb - automatic interactive visual stimulation
    SDL2 platform layer: window, palette, keyboard, mouse, help screen and
    on-screen text.  audio input is in sdl_audio.c, live glyphs in glyphs.c.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include <math.h>
#include "defs.h"
#include "breed.h"
#include "sound.h"

#if sdl_bomb

#include <SDL.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>
#include "analysis.h"
#include "bomb.h"
#include "iris.h"
#include "tune.h"
#include "sdl_bomb.h"

int mouse_x, mouse_y, mouse_down;
int sdl_fullscreen = 0;
int sdl_scale = 2;

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static Uint32 lut[256];
static Uint32 pixels[320 * 200];

/* drawing the sound (scope.c), only while something is heard */
void sdl_toggle_smooth(void);
void scope_draw(unsigned char *buf, int stride, int heard);
int scope_on(void);
static int scope_heard(void) { return analysis_get()->level > 0.02; }
static unsigned char scope_tmp[320 * 200];   /* for over iris */

/* the warp layer: each frame the previous output is
   zoomed, turned and wobbled, then blended in under the view's new frame,
   so its bright parts leave trails that flow.  the view itself is not
   touched: this is only how its picture is shown */
extern double warp_zoom, warp_rot, warp_amt, warp_echo;
static Uint32 warp_prev[320 * 200];
static Uint32 *warp_prev_hi = 0;       /* for smooth mode, iris_w x iris_h */
static int warp_live = 0, warp_live_w = 0;
static Uint32 warp_tick = 0;
static double warp_clock = 0;

/* px is w x h: 320x200, or the smooth picture.  scaled so both look the
   same, the bigger one just finer */
/* this frame's warp: advances the clock; 0 if the warp is off */
static int warp_step(double k, double *ca, double *sa, double *amp, double *m) {
  double dt, zf, ang;
  Uint32 now = SDL_GetTicks();
  dt = warp_tick ? (now - warp_tick) / 1000.0 : 1.0 / 60;
  warp_tick = now;
  if (dt > 0.05) dt = 0.05;
  if (warp_echo < 0.01 || rule.rule == rule_iris) return 0;
  warp_clock += dt;
  zf = exp((0.05 + 3.0 * warp_zoom) * dt);   /* up to ~3x a second */
  ang = 1.5 * warp_rot * dt;                 /* up to 1.5 radians a second */
  *ca = cos(ang) / zf; *sa = sin(ang) / zf;
  *amp = 12.0 * warp_amt * k;                /* wobble, in pixels */
  *m = warp_echo > 0.92 ? 0.92 : warp_echo;  /* share of the old picture */
  return 1;
}

static void warp_pass(Uint32 *px, int w, int h) {
  int x, y;
  double ca, sa, amp, m, k = w / 320.0;
  double hx = (w - 1) / 2.0, hy = (h - 1) / 2.0;
  Uint32 *prev = w == 320 ? warp_prev : warp_prev_hi;
  size_t bytes = (size_t) w * h * sizeof(Uint32);
  if (!warp_step(k, &ca, &sa, &amp, &m) || !prev) {
    warp_live = 0;
    return;
  }
  if (!warp_live || warp_live_w != w) {   /* start from the picture as it is */
    memcpy(prev, px, bytes);
    warp_live = 1;
    warp_live_w = w;
  }
  {
    int mi = (int) (m * 256), fade = 252;    /* trails fade, ~1.5% a frame */
    float xmax = w - 1.01f, ymax = h - 1.01f;
    static float *wob = 0;               /* the column wobble, per frame */
    static int wob_w = 0;
    if (wob_w != w) { free(wob); wob = malloc(sizeof(float) * w); wob_w = wob ? w : 0; }
    if (!wob) return;
    for (x = 0; x < w; x++) wob[x] = (float) (amp * cos(x / k * 0.035 + warp_clock * 1.3));
    for (y = 0; y < h; y++) {
      double cy = y - hy;
      double wy = amp * sin(y / k * 0.045 + warp_clock * 1.7);
      /* along a row the source moves in fixed steps: add, don't multiply */
      float sxr = (float) (hx - ca * hx - sa * cy + wy), dsx = (float) ca;
      float syr = (float) (hy - sa * hx + ca * cy), dsy = (float) sa;
      for (x = 0; x < w; x++, sxr += dsx, syr += dsy) {
        float sx = sxr, sy = syr + wob[x];
        Uint32 n = px[y * w + x], o = 0;
        int ix, iy, fx, fy, c;
        if (sx < 0) sx = 0; if (sx > xmax) sx = xmax;
        if (sy < 0) sy = 0; if (sy > ymax) sy = ymax;
        ix = (int) sx; iy = (int) sy;
        fx = (int) ((sx - ix) * 256); fy = (int) ((sy - iy) * 256);
        {
          const Uint32 *s0 = prev + iy * w + ix, *s1 = s0 + w;
          for (c = 0; c < 24; c += 8) {
            int a = (s0[0] >> c) & 255, b = (s0[1] >> c) & 255;
            int d = (s1[0] >> c) & 255, e = (s1[1] >> c) & 255;
            int top = a * 256 + (b - a) * fx, bot = d * 256 + (e - d) * fx;
            int wv = ((top * 256 + (bot - top) * fy) >> 16) * fade >> 8;
            int nv = (n >> c) & 255;
            /* real feedback: the warped old picture mixed into the new */
            o |= (Uint32) ((nv * (256 - mi) + wv * mi) >> 8) << c;
          }
        }
        px[y * w + x] = 0xff000000 | o;
      }
    }
  }
  memcpy(prev, px, bytes);
}

/* fluid transitions: when the view changes, the old view's last frame
   turns liquid.  each frame it is carried along a flow taken from the new
   view's own shapes (swirling along its contours, pouring toward its
   bright parts) while the new view grows through it, brightest (or
   darkest) structures first.  swirl direction, swirl against pour and
   which parts lead change every time; bass hits push the flow */
double sdl_blend_secs = 1.8;           /* -blend: average length; 0 = cut */
double sdl_blend_next = 1;             /* the next melt's length, times this */
static Uint32 last_rgb[320 * 200];     /* the previous frame, no overlays */
static float gr[320 * 200], gg[320 * 200], gb[320 * 200];   /* the liquid */
static float tr_[320 * 200], tg_[320 * 200], tb_[320 * 200];
static float lum[320 * 200];           /* the new view's brightness, 0..1 */
static Uint32 ghost_px[320 * 200];     /* liquid with per-pixel alpha */
static SDL_Texture *ghost_tex = NULL;
static double ghost_t = 0;             /* 1 just changed .. 0 gone */
static double ghost_len = 1.2, g_swirl = 1, g_pour = 0.5;
static int g_lead_dark = 0;
static Uint32 ghost_tick = 0, ghost_last = 0;
static int ghost_rule = -1;
static Uint32 ghost_end = 0;           /* when the last melt finished */
static int ghost_done = 0;             /* ... and there has been one */
extern double sound_bass_now(void);

/* seconds since the screen was last melting: 0 while a melt runs, a big
   number if none has */
double sdl_melt_clear_secs(void) {
  if (ghost_t > 0 && ghost_tex) return 0;
  if (!ghost_done) return 1e9;
  return (SDL_GetTicks() - ghost_end) / 1000.0;
}

static void ghost_begin(void) {
  if (ghost_rule >= 0 && rule.rule != ghost_rule && sdl_blend_secs > 0) {
    int i;
    if (!ghost_tex) {
      SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
      ghost_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, 320, 200);
      SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
      if (ghost_tex) SDL_SetTextureBlendMode(ghost_tex, SDL_BLENDMODE_BLEND);
    }
    if (ghost_tex) {
      for (i = 0; i < 320 * 200; i++) {
        Uint32 c = last_rgb[i];
        gr[i] = (float) ((c >> 16) & 255);
        gg[i] = (float) ((c >> 8) & 255);
        gb[i] = (float) (c & 255);
      }
      ghost_len = sdl_blend_secs * sdl_blend_next *
                  (0.75 + 0.5 * (rand() % 1000) / 1000.0);
      g_swirl = (rand() % 2 ? 1 : -1) * (0.6 + 0.8 * (rand() % 1000) / 1000.0);
      g_pour = (rand() % 1000) / 1000.0 * 1.2 - 0.3;   /* a little away .. toward */
      g_lead_dark = rand() % 4 == 0;
      ghost_t = 1;
      ghost_tick = ghost_last = SDL_GetTicks();
    }
  }
  ghost_rule = rule.rule;
  sdl_blend_next = 1;                  /* it was for this change only */
}

/* one step of the liquid, then its alpha against the new frame (in
   last_rgb by now) */
static void ghost_flow(void) {
  int x, y, i;
  double p, dt, push;
  Uint32 now = SDL_GetTicks();
  if (ghost_t <= 0 || !ghost_tex) return;
  ghost_t = 1 - (now - ghost_tick) / (1000.0 * ghost_len);
  dt = (now - ghost_last) / 1000.0;
  ghost_last = now;
  if (ghost_t <= 0) {
    ghost_t = 0;
    ghost_end = now;
    ghost_done = 1;
    return;
  }
  if (dt > 0.05) dt = 0.05;
  p = 1 - ghost_t;
  for (i = 0; i < 320 * 200; i++) {
    Uint32 c = last_rgb[i];
    lum[i] = (((c >> 16) & 255) * 0.3f + ((c >> 8) & 255) * 0.6f + (c & 255) * 0.1f) / 255.0f;
  }
  /* flow speed in pixels per second: builds up, bass shoves */
  push = (60 + 240 * p) * (1 + 1.5 * sound_bass_now()) * dt;
  for (y = 0; y < 200; y++)
    for (x = 0; x < 320; x++) {
      int xm = x > 0 ? x - 1 : x, xp = x < 319 ? x + 1 : x;
      int ym = y > 0 ? y - 1 : y, yp = y < 199 ? y + 1 : y;
      float dx = lum[y * 320 + xp] - lum[y * 320 + xm];
      float dy = lum[yp * 320 + x] - lum[ym * 320 + x];
      /* direction from the shapes, speed from push: soft-normalised so
         faint, low-contrast views flow as well as bold ones */
      float g = (float) sqrt(dx * dx + dy * dy) + 0.03f;
      dx /= g; dy /= g;
      /* along the contours (swirl) plus up the slope (pour) */
      float vx = (float) (push * (g_swirl * dy + g_pour * dx));
      float vy = (float) (push * (-g_swirl * dx + g_pour * dy));
      float sx = x - vx, sy = y - vy, fx, fy;
      int ix, iy, k;
      if (sx < 0) sx = 0; if (sx > 318.999f) sx = 318.999f;
      if (sy < 0) sy = 0; if (sy > 198.999f) sy = 198.999f;
      ix = (int) sx; iy = (int) sy; fx = sx - ix; fy = sy - iy;
      k = iy * 320 + ix;
#define BL(a) ((a[k] * (1 - fx) + a[k + 1] * fx) * (1 - fy) + \
               (a[k + 320] * (1 - fx) + a[k + 321] * fx) * fy)
      tr_[y * 320 + x] = BL(gr);
      tg_[y * 320 + x] = BL(gg);
      tb_[y * 320 + x] = BL(gb);
#undef BL
    }
  memcpy(gr, tr_, sizeof(gr)); memcpy(gg, tg_, sizeof(gg)); memcpy(gb, tb_, sizeof(gb));
  /* the new view comes through where it is bright (or dark) first */
  for (i = 0; i < 320 * 200; i++) {
    float key = g_lead_dark ? 1 - lum[i] : lum[i];
    float a = (float) (1.0 - (p * 1.6 + key * 0.6 - 0.3));    /* sweeps */
    int ia;
    if (a > 1) a = 1;
    if (a < 0) a = 0;
    a = a * a * (3 - 2 * a);
    ia = (int) (a * 255);
    ghost_px[i] = ((Uint32) ia << 24) | ((Uint32) gr[i] << 16) |
                  ((Uint32) gg[i] << 8) | (Uint32) gb[i];
  }
  SDL_UpdateTexture(ghost_tex, NULL, ghost_px, 320 * sizeof(Uint32));
}

static void ghost_draw(void) {
  if (ghost_t <= 0 || !ghost_tex) return;
  SDL_RenderCopy(renderer, ghost_tex, NULL, NULL);
}

/* keep this frame (without overlays) for the next transition */
static void ghost_keep(void) {
  int x, y;
  for (y = 0; y < 200; y++) {
    u_char *src = fb.p + y * fb.stride;
    Uint32 *dst = last_rgb + y * 320;
    for (x = 0; x < 320; x++) dst[x] = lut[src[x]];
  }
}
/* Iris draws above 320x200: its own texture, with the overlays on top */
static SDL_Texture *iris_tex = 0, *overlay_tex = 0;
static Uint32 *iris_argb = 0;
static int overlay_only = 0;

#define KB_SIZE 64
static int key_buffer[KB_SIZE];
static int kb0 = 0, kb1 = 0;

extern const unsigned char bomb_font5x8[95][8];
extern double fps;

const unsigned char *symbiote_reveal(double *alpha);
int sdl_message_no_likes(void) {
  sdl_message("no likes yet: F6 likes a look");
  return 0;
}

/* on-screen help (manual.txt), toggled with '?' or F1 like the windows version */
static int help_visible = 0;
static int help_top = 0;
static char **help_lines = NULL;
static int help_nlines = 0;
#define CELL_W 6
#define CELL_H 9
#define HELP_ROWS (200 / CELL_H - 1)   /* last row is the key hint */

/* typing a word to use as a glyph (tab) */
static int word_entry = 0;
static char word_buf[40];

/* a short note shown at the bottom of the screen (sdl_message) */
static char message_text[60];
static Uint32 message_until = 0;

/* performance mode (-perform, F9): messages go to the terminal, so the
   audience only ever sees the visuals.  Help, status and the word prompt
   still show when you open them. */
int sdl_quiet = 0;

void sdl_message(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(message_text, sizeof(message_text), fmt, ap);
  va_end(ap);
  if (sdl_quiet) {
    fprintf(stderr, "bomb: %s\n", message_text);
    return;
  }
  message_until = SDL_GetTicks() + 3000;
}

void sdl_push_key(int k);
static void push_key(int k) {
  int next = (kb1 + 1) % KB_SIZE;
  if (k <= 0 || next == kb0) return;
  key_buffer[kb1] = k;
  kb1 = next;
}

/* Bomb loads its data files (title.gif, cmap-data, suck/, ...) relative
   to DATA_DIR, which is "" by default.  If they are not in the current
   directory, look next to the executable. */
static void find_data_dir(void) {
  char buf[1024];
  char *base;
  if (0 == access(DATA_DIR "cmap-data", R_OK)) return;
  base = SDL_GetBasePath();
  if (base) {
    snprintf(buf, sizeof(buf), "%s%s", base, DATA_DIR "cmap-data");
    if (0 == access(buf, R_OK) && 0 != chdir(base)) perror(base);
    SDL_free(base);
  }
}

/* SDL already gives mouse events in 320x200 picture coordinates (the
   renderer's logical size converts them), at any window size, fullscreen
   or high-DPI; converting again put the pen in the wrong place */
static void update_mouse(int lx, int ly) {
  mouse_x = lx < 0 ? 0 : lx > 319 ? 319 : lx;
  mouse_y = ly < 0 ? 0 : ly > 199 ? 199 : ly;
}

static void toggle_fullscreen(void) {
  sdl_fullscreen = !sdl_fullscreen;
  SDL_SetWindowFullscreen(window,
      sdl_fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  SDL_ShowCursor(sdl_fullscreen ? SDL_DISABLE : SDL_ENABLE);
}

static void load_help(void) {
  char buf[1000], line[256];
  FILE *f;
  if (help_lines) return;
  snprintf(buf, sizeof(buf), "%smanual.txt", DATA_DIR);
  f = fopen(buf, "r");
  help_lines = malloc(sizeof(char *));
  if (!f) {
    help_lines[0] = strdup("manual.txt not found");
    help_nlines = 1;
    return;
  }
  while (fgets(buf, sizeof(buf), f)) {
    int i, j = 0;
    for (i = 0; buf[i] && j < (int) sizeof(line) - 1; i++) {
      if (buf[i] == '\r' || buf[i] == '\n') continue;
      if (buf[i] == '\t') {
        do line[j++] = ' '; while (j % 8 && j < (int) sizeof(line) - 1);
      } else
        line[j++] = buf[i];
    }
    line[j] = 0;
    help_lines = realloc(help_lines, sizeof(char *) * (help_nlines + 1));
    help_lines[help_nlines++] = strdup(line);
  }
  fclose(f);
}

static void help_scroll(int d) {
  int max_top = help_nlines - HELP_ROWS;
  help_top += d;
  if (help_top > max_top) help_top = max_top;
  if (help_top < 0) help_top = 0;
}

void sdl_toggle_help(void) {
  load_help();
  help_visible = !help_visible;
}

/* draw text into the 320x200 output, with a dark shadow so it reads over
   anything.  returns the x after the last character. */
static int draw_text(int x, int y, const char *s, Uint32 color) {
  for (; *s; s++, x += CELL_W) {
    int c = (unsigned char) *s, r, b;
    if (c < 32 || c > 126) c = '?';
    if (x + CELL_W > 320) break;
    for (r = 0; r < 8; r++) {
      int row = bomb_font5x8[c - 32][r];
      int yy = y + r;
      if (yy < 0 || yy >= 200) continue;
      for (b = 0; b < 5; b++)
        if (row & (0x10 >> b)) {
          int xx = x + b;
          if (xx + 1 < 320 && yy + 1 < 200)
            pixels[(yy + 1) * 320 + xx + 1] = 0xff000000;
          pixels[yy * 320 + xx] = color;
        }
    }
  }
  return x;
}

static void dim_rows(int y0, int y1) {
  int i;
  if (y0 < 0) y0 = 0;
  if (y1 > 200) y1 = 200;
  for (i = y0 * 320; i < y1 * 320; i++)
    pixels[i] = overlay_only ? 0xc0000000
              : 0xff000000 | ((pixels[i] >> 2) & 0x3f3f3f);
}

static void draw_overlays(void) {
  char buf[100];
  if (help_visible) {
    int i;
    dim_rows(0, 200);
    for (i = 0; i < HELP_ROWS; i++) {
      int line = help_top + i;
      if (line < help_nlines)
        draw_text(2, 1 + i * CELL_H, help_lines[line], 0xffffffff);
    }
    snprintf(buf, sizeof(buf), " ?/esc close  arrows pgup pgdn scroll  %d%% ",
             help_nlines > HELP_ROWS
               ? 100 * help_top / (help_nlines - HELP_ROWS) : 100);
    draw_text(2, 200 - CELL_H + 1, buf, 0xffffd060);
  }
  /* ^F: audio level, peak, bias (ambient level), frame rate, gain;
     then the frequency bands and tempo */
  if (display_fps) {
    int y = help_visible ? 200 - 4 * CELL_H : 1;
    char tempo[24] = "";
    {
      /* the tempo listen mode uses: tapped, else BTrack's, else aubio's,
         else bomb's own kick timing */
      double bpm = tempo_from_taps ? tempo_bpm
                 : analysis_btrack_bpm() > 0 ? analysis_btrack_bpm()
                 : analysis_bpm() > 0 ? analysis_bpm() : tempo_bpm;
      if (bpm > 0)
        snprintf(tempo, sizeof(tempo), "%3.0f bpm%s", bpm,
                 tempo_from_taps ? " tap" : "");
    }
    if (sound_autogain_on)
      snprintf(buf, sizeof(buf), "%03d %03d %03d %5.1f fps  gain %+d auto %+.0f",
               sound_level, max_power, min_power, fps, sound_gain,
               sound_autogain_db());
    else
      snprintf(buf, sizeof(buf), "%03d %03d %03d %5.1f fps  gain %+d",
               sound_level, max_power, min_power, fps, sound_gain);
    if (!help_visible) dim_rows(0, 2 * CELL_H);
    draw_text(2, y, buf, 0xff80ff80);
    snprintf(buf, sizeof(buf), "B%02d M%02d H%02d  %s  %s%s",
             band_level[BAND_BASS], band_level[BAND_MID],
             band_level[BAND_HIGH], tempo,
             sound_patch_name(),
             camera_active ? "  cam" : word_active ? "  word" : "");
    draw_text(2, y + CELL_H, buf, 0xff80ff80);
    {
      const analysis_t *a = analysis_get();
      extern int sdl_note_glow;
      if (!help_visible) dim_rows(2 * CELL_H, 3 * CELL_H);
      extern const char *warp_style_name(void);
      extern const char *scope_name(void);
      snprintf(buf, sizeof(buf), "int %d den %d bri %d pit %d %s sens %+d %s %s",
               (int) (9.99 * a->intensity), (int) (9.99 * a->density),
               (int) (9.99 * a->brightness), (int) (9.99 * a->pitch),
               sdl_note_glow ? "*" : " ", sound_sens, warp_style_name(),
               scope_name());
      draw_text(2, y + 2 * CELL_H, buf, 0xff80ff80);
      {
        extern int look_bred;
        int breed_likes(void); void breed_load(void);
        breed_load();
        snprintf(buf, sizeof(buf), "likes %d%s%s%s", breed_likes(),
                 look_bred ? "  bred" : "",
                 look_bred > BK_SAME ? " " : "",
                 look_bred > BK_SAME ? breed_kind_label(look_bred) : "");
        {
          extern int symbiote_on;
          extern double symbiote_ms;
          if (symbiote_on && look_bred == BK_SYMBIOTE) {
            int k = (int) strlen(buf);
            snprintf(buf + k, sizeof(buf) - k, " %.1fms", symbiote_ms);
          }
        }
        draw_text(2, y + 3 * CELL_H, buf, 0xff80ff80);
      }
      {
        void bomb_cut_label(char *buf, int n, int vote);
        bomb_cut_label(buf, sizeof(buf), 0);   /* the cut rotation */
        if (buf[0]) {
          if (!help_visible) dim_rows(4 * CELL_H, 5 * CELL_H);
          draw_text(2, y + 4 * CELL_H, buf, 0xff80ff80);
        }
      }
    }
  }
  if (tune_active && !help_visible && !word_entry) {
    char l1[80], l2[80];
    tune_status(l1, l2, sizeof(l1), fps);
    dim_rows(200 - 3 * CELL_H - 2, 200 - CELL_H - 1);
    draw_text(2, 200 - 3 * CELL_H, l1, 0xffffffff);
    draw_text(2, 200 - 2 * CELL_H, l2, 0xffffd060);
  }
  if (word_entry && sdl_quiet) {
    /* performance mode: type blind; the word shows as a glyph on return */
  } else if (word_entry) {
    snprintf(buf, sizeof(buf), "word: %s_", word_buf);
    dim_rows(200 - 2 * CELL_H - 2, 200);
    draw_text(2, 200 - 2 * CELL_H, buf, 0xffffffff);
    draw_text(2, 200 - CELL_H, "return: use as glyph   esc: cancel",
              0xffffd060);
  } else if (SDL_GetTicks() < message_until && !help_visible) {
    dim_rows(200 - CELL_H - 1, 200);
    draw_text(2, 200 - CELL_H, message_text, 0xffffd060);
  }
}

static void word_key(SDL_Keycode s) {
  int n = strlen(word_buf);
  if (s == SDLK_ESCAPE) {
    word_entry = 0;
  } else if (s == SDLK_RETURN || s == SDLK_KP_ENTER) {
    word_entry = 0;
    glyph_set_word(word_buf);     /* empty: clears the word */
  } else if (s == SDLK_BACKSPACE && n) {
    word_buf[n - 1] = 0;
  }
}

static void pump_events(void) {
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    switch (e.type) {
    case SDL_QUIT:
      push_key(27);
      break;
    case SDL_TEXTINPUT:
      /* printable characters, already shifted ('?', 'A', '!', ...) */
      if (!(SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))) {
        unsigned char c = (unsigned char) e.text.text[0];
        int n = strlen(word_buf);
        const char *tm;
        if (word_entry) {
          if (c >= 32 && c < 127 && n < (int) sizeof(word_buf) - 1) {
            word_buf[n] = c;
            word_buf[n + 1] = 0;
          }
        } else if (tune_active && (tm = tune_key(c, fps)) != 0) {
          sdl_message("%s", tm);
        } else if ('?' == c) sdl_toggle_help();
        else if (c >= 32 && c < 127) push_key(c);
      }
      break;
    case SDL_KEYDOWN: {
      SDL_Keycode s = e.key.keysym.sym;
      Uint16 mod = e.key.keysym.mod;
      if (word_entry && !(mod & KMOD_GUI)) {
        word_key(s);
      } else if (mod & KMOD_GUI) {
        /* cmd-q quits, cmd-f / cmd-enter toggle fullscreen */
        if (s == SDLK_q) push_key(3);
        else if (s == SDLK_f || s == SDLK_RETURN) toggle_fullscreen();
      } else if (mod & KMOD_CTRL) {
        /* new controls, on keys bomb doesn't see so they work in every
           organ: ^B bands, ^T tap tempo, ^W webcam */
        if (s == SDLK_b) sound_cycle_patch();
        else if (s == SDLK_t) sdl_tap_tempo();
        else if (s == SDLK_w) glyph_toggle_camera();
        else if (s >= SDLK_a && s <= SDLK_z) push_key(s - SDLK_a + 1);
      } else if (s == SDLK_TAB) {
        word_entry = 1;         /* type a word to use as a glyph */
        word_buf[0] = 0;
        if (sdl_quiet)
          fprintf(stderr, "bomb: type a word (return: use as glyph, esc: cancel)\n");
      } else if (s == SDLK_F10) {
        void bomb_cut_toggle(void);
        bomb_cut_toggle();            /* cut rotation on / off */
      } else if (s == SDLK_F9) {
        sdl_quiet = !sdl_quiet;
        message_until = 0;
        if (sdl_quiet) fprintf(stderr, "bomb: on-screen messages off (F9)\n");
        else sdl_message("on-screen messages on (F9 hides)");
      } else if (s == SDLK_F8) {
        extern int breed_pending;
        breed_pending = 1;            /* bomb breeds before its next view change */
      } else if (s == SDLK_F6 || s == SDLK_F7) {
        void tune_vote(int up);
        tune_vote(s == SDLK_F6);
      } else if (s == SDLK_F5) {
        sdl_toggle_smooth();
      } else if (s == SDLK_F4) {
        extern void scope_next(void);
        scope_next();
      } else if (s == SDLK_F3) {
        extern void warp_style_next(void);
        warp_style_next();
      } else if (s == SDLK_F2) {
        bomb_set_rule(rule_iris);   /* the kaleidoscope tunnel */
        sdl_message("iris %dx%d", iris_w, iris_h);
      } else if (s == SDLK_F1 || s == SDLK_HELP) {
        sdl_toggle_help();
      } else if (help_visible && s == SDLK_ESCAPE) {
        help_visible = 0;
      } else if (help_visible && (s == SDLK_UP || s == SDLK_DOWN ||
                                  s == SDLK_PAGEUP || s == SDLK_PAGEDOWN ||
                                  s == SDLK_HOME || s == SDLK_END)) {
        help_scroll(s == SDLK_UP ? -1 : s == SDLK_DOWN ? 1 :
                    s == SDLK_PAGEUP ? -(HELP_ROWS - 2) :
                    s == SDLK_PAGEDOWN ? HELP_ROWS - 2 :
                    s == SDLK_HOME ? -100000 : 100000);
      } else if (s == SDLK_ESCAPE) {
        push_key(27);
      } else if (s == SDLK_UP) {
        sound_gain++;           /* audio input gain, as on windows */
      } else if (s == SDLK_DOWN) {
        sound_gain--;
      } else if (s == SDLK_LEFT) {
        sound_adjust_sens(-1);  /* sensitivity of sound patches */
      } else if (s == SDLK_RIGHT) {
        sound_adjust_sens(1);
      } else if (tune_active && (s == SDLK_RETURN || s == SDLK_KP_ENTER ||
                                 s == SDLK_BACKSPACE)) {
        const char *m = tune_key(s == SDLK_BACKSPACE ? '\b' : '\n', fps);
        if (m) sdl_message("%s", m);
      } else if (s == SDLK_RETURN || s == SDLK_KP_ENTER) {
        push_key('\n');         /* ends a typed-in parameter value */
      } else if (s == SDLK_F11) {
        toggle_fullscreen();
      }
      break;
    }
    case SDL_AUDIODEVICEREMOVED:
      if (e.adevice.iscapture) sound_input_removed(e.adevice.which);
      break;
    case SDL_MOUSEBUTTONDOWN:
      mouse_down = 1;
      update_mouse(e.button.x, e.button.y);
      break;
    case SDL_MOUSEBUTTONUP:
      mouse_down = 0;
      break;
    case SDL_MOUSEMOTION:
      update_mouse(e.motion.x, e.motion.y);
      break;
    case SDL_MOUSEWHEEL:
      if (help_visible) help_scroll(-3 * e.wheel.y);
      break;
    }
  }
}

void sdl_init(void) {
  Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
  int i;

  if (SDL_Init(SDL_INIT_VIDEO) < 0) {
    fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    exit(1);
  }
  atexit(SDL_Quit);
  find_data_dir();

  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
  if (sdl_fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
  window = SDL_CreateWindow("bomb", SDL_WINDOWPOS_CENTERED,
                            SDL_WINDOWPOS_CENTERED,
                            320 * sdl_scale, 200 * sdl_scale, flags);
  if (!window) {
    fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
    exit(1);
  }
  renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
  if (!renderer) renderer = SDL_CreateRenderer(window, -1, 0);
  if (!renderer) {
    fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
    exit(1);
  }
  SDL_RenderSetLogicalSize(renderer, 320, 200);
  texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                              SDL_TEXTUREACCESS_STREAMING, 320, 200);
  if (sdl_fullscreen) SDL_ShowCursor(SDL_DISABLE);
  SDL_StartTextInput();

  for (i = 0; i < 256; i++)
    lut[i] = 0xff000000 | (i << 16) | (i << 8) | i;

  fb.p = calloc(320 * 200, 1);
  fb.stride = 320;
  fb.width = 320;
  fb.height = 200;
}

int sdl_getkey(void) {
  int r;
  pump_events();
  if (kb0 != kb1) {
    r = key_buffer[kb0];
    kb0 = (kb0 + 1) % KB_SIZE;
    return r;
  }
  return 0;
}

/* bomb's palette as set; the sound patch's brightness, saturation and
   tint are applied to it on each flush, so they never build up */
static int raw_cmap[256 * 3];

void sdl_set_cmap(int first, int n, int *cmap) {
  int i;
  for (i = first; i < first + n && i < 256; i++) {
    raw_cmap[3*i] = cmap[3*i];
    raw_cmap[3*i+1] = cmap[3*i+1];
    raw_cmap[3*i+2] = cmap[3*i+2];
  }
}

static void build_lut(void) {
  int c[256 * 3], i;
  sound_palette_filter(raw_cmap, c);
  for (i = 0; i < 256; i++)
    lut[i] = 0xff000000 | ((c[3*i] & 255) << 16)
           | ((c[3*i+1] & 255) << 8) | (c[3*i+2] & 255);
}

/* the high-resolution picture's textures, shared by iris and smooth */
static int ensure_hi(void) {
  if (!iris_tex) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    iris_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                 SDL_TEXTUREACCESS_STREAMING, iris_w, iris_h);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    overlay_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                    SDL_TEXTUREACCESS_STREAMING, 320, 200);
    iris_argb = malloc(sizeof(Uint32) * iris_w * iris_h);
    if (!iris_tex || !overlay_tex || !iris_argb) return 0;
    SDL_SetTextureBlendMode(overlay_tex, SDL_BLENDMODE_BLEND);
  }
  return iris_argb != 0;
}

/* smooth (F5, -smooth): bomb's 320x200 frame shown at iris_w x iris_h with
   its palette indices interpolated before colouring, so the heat fields'
   contours come out sharp at full resolution.  the views still run at
   320x200; the warp layer runs at full resolution here */
int sdl_smooth = 1;            /* -pixels starts with it off */
static int *sm_x0 = 0, *sm_fx = 0, *sm_y0 = 0, *sm_fy = 0;

void sdl_toggle_smooth(void) {
  sdl_smooth = !sdl_smooth;
  sdl_message("%s", sdl_smooth ? "smooth" : "pixels");
}

static void smooth_tables(void) {
  int i;
  sm_x0 = malloc(sizeof(int) * iris_w); sm_fx = malloc(sizeof(int) * iris_w);
  sm_y0 = malloc(sizeof(int) * iris_h); sm_fy = malloc(sizeof(int) * iris_h);
  if (!sm_x0 || !sm_fx || !sm_y0 || !sm_fy) return;
  for (i = 0; i < iris_w; i++) {
    double s = (i + 0.5) * 320.0 / iris_w - 0.5;
    if (s < 0) s = 0;
    if (s > 318.999) s = 318.999;
    sm_x0[i] = (int) s; sm_fx[i] = (int) ((s - (int) s) * 256);
  }
  for (i = 0; i < iris_h; i++) {
    double s = (i + 0.5) * 200.0 / iris_h - 0.5;
    if (s < 0) s = 0;
    if (s > 198.999) s = 198.999;
    sm_y0[i] = (int) s; sm_fy[i] = (int) ((s - (int) s) * 256);
  }
}

/* the warp on the graphics card, for smooth mode: the previous output is
   drawn through a mesh carrying the same zoom, turn and wobble as
   warp_pass, faded and mixed in over the new frame */
#define GW_NX 48
#define GW_NY 30
static SDL_Texture *gw_a = 0, *gw_b = 0;   /* previous output, this output */
static int gw_live = 0, gw_failed = 0;

static SDL_Texture *gpu_warp(SDL_Texture *frame) {
  static SDL_Vertex v[(GW_NX + 1) * (GW_NY + 1)];
  static int ix[GW_NX * GW_NY * 6], ix_ready = 0;
  double ca, sa, amp, m, k = iris_w / 320.0;
  double hx = (iris_w - 1) / 2.0, hy = (iris_h - 1) / 2.0;
  int i, j, n = 0;
  SDL_Texture *t;
  if (!warp_step(k, &ca, &sa, &amp, &m)) { gw_live = 0; return frame; }
  if (gw_failed) return frame;
  if (!gw_a) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    gw_a = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                             SDL_TEXTUREACCESS_TARGET, iris_w, iris_h);
    gw_b = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                             SDL_TEXTUREACCESS_TARGET, iris_w, iris_h);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (!gw_a || !gw_b || !SDL_RenderTargetSupported(renderer)) {
      gw_failed = 1;
      return frame;
    }
  }
  if (!ix_ready) {
    for (j = 0; j < GW_NY; j++)
      for (i = 0; i < GW_NX; i++) {
        int a = j * (GW_NX + 1) + i;
        ix[n++] = a; ix[n++] = a + 1; ix[n++] = a + GW_NX + 1;
        ix[n++] = a + 1; ix[n++] = a + GW_NX + 2; ix[n++] = a + GW_NX + 1;
      }
    ix_ready = 1;
  }
  if (!gw_live) {                      /* start from the picture as it is */
    SDL_SetRenderTarget(renderer, gw_a);
    SDL_SetTextureBlendMode(frame, SDL_BLENDMODE_NONE);
    SDL_RenderCopy(renderer, frame, NULL, NULL);
    gw_live = 1;
  }
  for (j = 0, n = 0; j <= GW_NY; j++)
    for (i = 0; i <= GW_NX; i++, n++) {
      double x = (double) i * (iris_w - 1) / GW_NX, y = (double) j * (iris_h - 1) / GW_NY;
      double cx = x - hx, cy = y - hy;
      double sx = hx + ca * cx - sa * cy + amp * sin(y / k * 0.045 + warp_clock * 1.7);
      double sy = hy + sa * cx + ca * cy + amp * cos(x / k * 0.035 + warp_clock * 1.3);
      if (sx < 0) sx = 0; if (sx > iris_w - 1) sx = iris_w - 1;
      if (sy < 0) sy = 0; if (sy > iris_h - 1) sy = iris_h - 1;
      v[n].position.x = (float) (i == GW_NX ? iris_w : x);
      v[n].position.y = (float) (j == GW_NY ? iris_h : y);
      v[n].tex_coord.x = (float) ((sx + 0.5) / iris_w);
      v[n].tex_coord.y = (float) ((sy + 0.5) / iris_h);
      v[n].color.r = v[n].color.g = v[n].color.b = 252;     /* the fade */
      v[n].color.a = (Uint8) (m * 255);                     /* the mix */
    }
  SDL_SetRenderTarget(renderer, gw_b);
  SDL_SetTextureBlendMode(frame, SDL_BLENDMODE_NONE);
  SDL_RenderCopy(renderer, frame, NULL, NULL);
  SDL_SetTextureBlendMode(gw_a, SDL_BLENDMODE_BLEND);
  SDL_RenderGeometry(renderer, gw_a, v, n, ix, GW_NX * GW_NY * 6);
  SDL_SetRenderTarget(renderer, NULL);
  t = gw_a; gw_a = gw_b; gw_b = t;     /* this output is next frame's past */
  return gw_a;
}

/* bomb's 320x200 indices, interpolated up to iris_w x iris_h */
static void smooth_indices(u_char *out) {
  int x, y;
  for (y = 0; y < iris_h; y++) {
    const u_char *r0 = fb.p + sm_y0[y] * fb.stride, *r1 = r0 + fb.stride;
    int fy = sm_fy[y];
    u_char *o = out + y * iris_w;
    for (x = 0; x < iris_w; x++) {
      int x0 = sm_x0[x], fx = sm_fx[x];
      int a = r0[x0], b = r0[x0 + 1], c = r1[x0], d = r1[x0 + 1];
      int top, bot;
      /* across the palette's seam (255 next to 0) take the short way */
      if (b - a > 128) b -= 256; else if (a - b > 128) b += 256;
      if (c - a > 128) c -= 256; else if (a - c > 128) c += 256;
      if (d - a > 128) d -= 256; else if (a - d > 128) d += 256;
      top = a * 256 + (b - a) * fx;
      bot = c * 256 + (d - c) * fx;
      o[x] = (u_char) (((top * 256 + (bot - top) * fy + 32768) >> 16) & 255);
    }
  }
}

static int flush_smooth(void) {
  int x, y;
  if (!sdl_smooth || rule.rule == rule_iris || !ensure_hi()) return 0;
  if (!sm_fy) smooth_tables();
  if (!sm_fy) return 0;
  {
    /* the interpolated indices only change when bomb's frame does (about
       30 times a second); the palette cycles every frame, so keep them */
    static u_char last_fb[320 * 200], *hi_idx = 0;
    int changed = 0, i, n = iris_w * iris_h;
    if (!hi_idx) { hi_idx = malloc(n); changed = 1; }
    if (!hi_idx) return 0;
    for (y = 0; y < 200; y++)
      if (memcmp(last_fb + y * 320, fb.p + y * fb.stride, 320)) {
        memcpy(last_fb + y * 320, fb.p + y * fb.stride, 320);
        changed = 1;
      }
    if (changed) smooth_indices(hi_idx);
    for (i = 0; i < n; i++) iris_argb[i] = lut[hi_idx[i]];
  }
  /* a 320x200 copy for the transitions */
  for (y = 0; y < 200; y++)
    for (x = 0; x < 320; x++)
      last_rgb[y * 320 + x] = iris_argb[(y * iris_h / 200 + iris_h / 400) * iris_w
                                        + x * iris_w / 320 + iris_w / 640];
  ghost_flow();
  SDL_UpdateTexture(iris_tex, NULL, iris_argb, iris_w * sizeof(Uint32));
  {
    SDL_Texture *shown = gpu_warp(iris_tex);
    memset(pixels, 0, sizeof(pixels));
    overlay_only = 1;
    draw_overlays();
    overlay_only = 0;
    SDL_UpdateTexture(overlay_tex, NULL, pixels, 320 * sizeof(Uint32));
    SDL_RenderClear(renderer);
    SDL_SetTextureBlendMode(shown, SDL_BLENDMODE_NONE);
    SDL_RenderCopy(renderer, shown, NULL, NULL);
    ghost_draw();
    SDL_RenderCopy(renderer, overlay_tex, NULL, NULL);
    SDL_RenderPresent(renderer);
  }
  pump_events();
  return 1;
}

static int flush_iris(void) {
  const unsigned char *src = iris_pixels();
  int i, n = iris_w * iris_h;
  if (rule.rule != rule_iris || !src || !ensure_hi()) return 0;
  {
    /* a symbiote's hidden view revealed into the tunnel, as in other views */
    double a;
    const unsigned char *h = symbiote_reveal(&a);
    if (a > 0.02) {
      int x, y, k = (int) (a * 0.85 * 256);
      for (y = 0, i = 0; y < iris_h; y++) {
        const unsigned char *q = h + (y * 200 / iris_h) * 320;
        for (x = 0; x < iris_w; x++, i++) {
          int v = src[i], d = q[x * 320 / iris_w] - v;
          if (d > 128) d -= 256; else if (d < -128) d += 256;
          iris_argb[i] = lut[(v + ((d * k) >> 8)) & 255];
        }
      }
    } else
      for (i = 0; i < n; i++) iris_argb[i] = lut[src[i]];
  }
  SDL_UpdateTexture(iris_tex, NULL, iris_argb, iris_w * sizeof(Uint32));
  memset(pixels, 0, sizeof(pixels));
  if (scope_on()) {                         /* over the tunnel */
    int k;
    memset(scope_tmp, 0, sizeof(scope_tmp));
    scope_draw(scope_tmp, 320, scope_heard());
    for (k = 0; k < 320 * 200; k++)
      if (scope_tmp[k]) pixels[k] = lut[scope_tmp[k]] | 0xff000000;
  }
  overlay_only = 1;
  draw_overlays();
  overlay_only = 0;
  SDL_UpdateTexture(overlay_tex, NULL, pixels, 320 * sizeof(Uint32));
  SDL_RenderClear(renderer);
  SDL_RenderCopy(renderer, iris_tex, NULL, NULL);
  ghost_draw();
  SDL_RenderCopy(renderer, overlay_tex, NULL, NULL);
  SDL_RenderPresent(renderer);
  pump_events();
  return 1;
}

void sdl_flush(void) {
  int x, y;
  build_lut();
  /* the sound's shape goes into bomb's own frame, in palette indices, so
     the rug views melt it on their next step */
  {
    /* a symbiote's hidden view, revealed on beats and fading out: each
       pixel pulled toward the hidden view's index the short way round */
    double a;
    const unsigned char *h = symbiote_reveal(&a);
    if (a > 0.02 && rule.rule != rule_iris) {
      int x, y, k = (int) (a * 0.85 * 256);
      for (y = 0; y < 200; y++) {
        u_char *p = fb.p + y * fb.stride;
        const unsigned char *q = h + y * 320;
        for (x = 0; x < 320; x++) {
          int d = q[x] - p[x];
          if (d > 128) d -= 256; else if (d < -128) d += 256;
          p[x] = (u_char) ((p[x] + ((d * k) >> 8)) & 255);
        }
      }
    }
  }
  if (rule.rule != rule_iris) scope_draw(fb.p, fb.stride, scope_heard());
  ghost_begin();
  if (rule.rule == rule_iris) { ghost_keep(); ghost_flow(); }
  if (flush_iris()) return;
  if (flush_smooth()) return;
  for (y = 0; y < 200; y++) {
    u_char *src = fb.p + y * fb.stride;
    Uint32 *dst = pixels + y * 320;
    for (x = 0; x < 320; x++)
      dst[x] = lut[src[x]];
  }
  warp_pass(pixels, 320, 200);
  memcpy(last_rgb, pixels, sizeof(last_rgb));
  ghost_flow();
  draw_overlays();
  SDL_UpdateTexture(texture, NULL, pixels, 320 * sizeof(Uint32));
  SDL_RenderClear(renderer);
  SDL_RenderCopy(renderer, texture, NULL, NULL);
  ghost_draw();
  SDL_RenderPresent(renderer);
  pump_events();
}

void sdl_display_manual(void) {
  sdl_toggle_help();
}

/* called by bomb_work once per frame */
void sdl_frame(int frame) {
  sdl_sound_frame(frame);
  glyph_frame(frame);
}

#endif /* sdl_bomb */

void sdl_push_key(int k) { push_key(k); }

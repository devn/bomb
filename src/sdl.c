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
#include "picture.h"
#include "framelog.h"
#include "steady.h"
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
#include "ribbons.h"
#include "brush.h"
#include "liquid.h"
#include "status.h"
#include "fx.h"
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
static int warp_live = 0;
static Uint32 warp_tick = 0;

/* this frame's warp: advances the clock; 0 if the warp is off */
static int warp_step(double k, double *ca, double *sa, double *amp, double *m) {
  double dt, zf, ang;
  Uint32 now = SDL_GetTicks();
  dt = warp_tick ? (now - warp_tick) / 1000.0 : 1.0 / 60;
  warp_tick = now;
  if (dt > 0.05) dt = 0.05;
  if (warp_echo < 0.01 || rule.rule == rule_iris || rule.rule == rule_ribbons) return 0;
  zf = exp((0.05 + 3.0 * warp_zoom) * dt);   /* up to ~3x a second */
  ang = 1.5 * warp_rot * dt;                 /* up to 1.5 radians a second */
  *ca = cos(ang) / zf; *sa = sin(ang) / zf;
  *amp = 12.0 * warp_amt * k;                /* liquid's pull, in pixels */
  *m = warp_echo > 0.92 ? 0.92 : warp_echo;  /* share of the old picture */
  return 1;
}

/* px is the 320x200 picture */
static void warp_pass(Uint32 *px, int w, int h) {
  int x, y;
  double ca, sa, amp, m, k = w / 320.0;
  double hx = (w - 1) / 2.0, hy = (h - 1) / 2.0;
  Uint32 *prev = warp_prev;
  size_t bytes = (size_t) w * h * sizeof(Uint32);
  if (!warp_step(k, &ca, &sa, &amp, &m)) {
    warp_live = 0;
    return;
  }
  if (!warp_live) {   /* start from the picture as it is */
    memcpy(prev, px, bytes);
    warp_live = 1;
  }
  {
    int mi = (int) (m * 256), fade = 252;    /* trails fade, ~1.5% a frame */
    float xmax = w - 1.01f, ymax = h - 1.01f;
    /* liquid's pull, worked out every 8 pixels and drawn straight between */
    static float pull[200 / 8 + 2][320 / 8 + 2][2];
    int wet = amp > 0.001, i, j;
    for (j = 0; wet && j < 200 / 8 + 2; j++)
      for (i = 0; i < 320 / 8 + 2; i++) {
        double dx, dy;
        liquid_at(&liquid_now, (i * 8 - hx) / k, (j * 8 - hy) / k, &dx, &dy);
        pull[j][i][0] = (float) (amp * dx);
        pull[j][i][1] = (float) (amp * dy);
      }
    for (y = 0; y < h; y++) {
      double cy = y - hy;
      float down = (y & 7) / 8.0f;
      /* along a row the source moves in fixed steps: add, don't multiply */
      float sxr = (float) (hx - ca * hx - sa * cy), dsx = (float) ca;
      float syr = (float) (hy - sa * hx + ca * cy), dsy = (float) sa;
      for (x = 0; x < w; x++, sxr += dsx, syr += dsy) {
        float sx = sxr, sy = syr;
        Uint32 n = px[y * w + x], o = 0;
        int ix, iy, fx, fy, c;
        if (wet) {
          const float *p = pull[y >> 3][x >> 3], *q = pull[(y >> 3) + 1][x >> 3];
          float on = (x & 7) / 8.0f;
          float l0 = p[0] + (q[0] - p[0]) * down, l1 = p[1] + (q[1] - p[1]) * down;
          float r0 = p[2] + (q[2] - p[2]) * down, r1 = p[3] + (q[3] - p[3]) * down;
          sx += l0 + (r0 - l0) * on;
          sy += l1 + (r1 - l1) * on;
        }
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
static float liquid_a[320 * 200][4], liquid_b[320 * 200][4];
static float (*liquid)[4] = liquid_a, (*liquid_next)[4] = liquid_b;   /* r, g, b, - */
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
        liquid[i][0] = (float) ((c >> 16) & 255);
        liquid[i][1] = (float) ((c >> 8) & 255);
        liquid[i][2] = (float) (c & 255);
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
  int i;
  float (*t)[4];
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
  /* along the contours (swirl) plus up the slope (pour) */
  picture_melt(lum, liquid, liquid_next, (float) (push * g_swirl),
               (float) (push * g_pour));
  t = liquid; liquid = liquid_next; liquid_next = t;
  picture_melt_alpha(lum, liquid, p, g_lead_dark, ghost_px);
  SDL_UpdateTexture(ghost_tex, NULL, ghost_px, 320 * sizeof(Uint32));
}

/* the picture on the window, with the music's slow zoom and sway: always
   as big as the window or bigger, so the edges stay covered.  -pixels
   keeps still, since its square pixels would crawl */
extern double sound_view_zoom, sound_view_turn;
static int picture_moves = 0;

/* SDL's software renderer leaves holes in a turned copy bigger than the
   window */
static int can_move(void) {
  static int can = -1;
  SDL_RendererInfo i;
  if (can < 0)
    can = SDL_GetRendererInfo(renderer, &i) == 0 &&
          (i.flags & SDL_RENDERER_ACCELERATED) != 0;
  return can;
}

static void picture_copy(SDL_Texture *t) {
  double z = sound_view_zoom;
  if (!picture_moves || (z == 1 && sound_view_turn == 0))
    SDL_RenderCopy(renderer, t, NULL, NULL);
  else {
    SDL_FRect r;
    r.w = (float) (320 * z); r.h = (float) (200 * z);
    r.x = (320 - r.w) / 2; r.y = (200 - r.h) / 2;
    SDL_RenderCopyExF(renderer, t, NULL, &r, sound_view_turn, NULL, SDL_FLIP_NONE);
  }
}

static void ghost_draw(void) {
  if (ghost_t <= 0 || !ghost_tex) return;
  picture_copy(ghost_tex);
}

/* ---- mirrors and tunnel (fx.h) ------------------------------------------
   the finished picture, any melt and all, goes into a texture first; then
   the tunnel lays it over its own past, and the mirrors fold what comes out */
extern fx_t picture_fx;
static SDL_Texture *fx_scene = 0, *fx_past_tex = 0, *fx_out = 0;
static int fx_failed = 0, fx_running = 0;

static SDL_Texture *fx_target(void) {
  SDL_Texture *t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                     SDL_TEXTUREACCESS_TARGET, iris_w, iris_h);
  if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  return t;
}

static int fx_ready(void) {
  if (fx_failed) return 0;
  if (!fx_scene) {
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    fx_scene = fx_target();
    fx_past_tex = fx_target();
    fx_out = fx_target();
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    if (!fx_scene || !fx_past_tex || !fx_out || !can_move()) fx_failed = 1;
  }
  return !fx_failed;
}

static void fx_onto(SDL_Texture *t) {      /* in the window's 320x200 units */
  SDL_SetRenderTarget(renderer, t);
  if (t) SDL_RenderSetScale(renderer, iris_w / 320.0f, iris_h / 200.0f);
}

static void fx_mesh(SDL_Texture *t, const fx_vertex_t *m, int n, const int *ix,
                    int nix, double alpha) {
  static SDL_Vertex v[FX_GRID_VERTS > FX_MIRROR_VERTS ? FX_GRID_VERTS : FX_MIRROR_VERTS];
  int i;
  for (i = 0; i < n; i++) {
    v[i].position.x = m[i].x; v[i].position.y = m[i].y;
    v[i].tex_coord.x = m[i].u; v[i].tex_coord.y = m[i].v;
    v[i].color.r = v[i].color.g = v[i].color.b = (Uint8) (255 * m[i].shade + 0.5f);
    v[i].color.a = (Uint8) (255 * m[i].alpha * alpha + 0.5);
  }
  SDL_RenderGeometry(renderer, t, v, n, ix, nix);
}

static void picture_show(SDL_Texture *picture) {
  static fx_vertex_t m[FX_GRID_VERTS > FX_MIRROR_VERTS ? FX_GRID_VERTS : FX_MIRROR_VERTS];
  static int ix[FX_GRID_INDICES], ix_ready = 0;
  fx_t *f = &picture_fx;
  SDL_Texture *t;
  if ((f->mirrors_open <= 0 && f->tunnel_open <= 0) || !fx_ready()) {
    fx_running = 0;
    picture_copy(picture);
    ghost_draw();
    return;
  }
  if (!ix_ready) { fx_grid_indices(ix); ix_ready = 1; }
  fx_onto(fx_scene);
  picture_copy(picture);
  ghost_draw();
  t = fx_scene;
  if (f->tunnel_open <= 0) fx_running = 0;
  else {
    if (!fx_running) {                     /* the first copy: as it is now */
      fx_onto(fx_past_tex);
      SDL_RenderCopy(renderer, fx_scene, NULL, NULL);
      fx_running = 1;
    }
    fx_onto(fx_out);
    SDL_RenderCopy(renderer, fx_scene, NULL, NULL);
    fx_past(f, m);
    fx_mesh(fx_past_tex, m, FX_GRID_VERTS, ix, FX_GRID_INDICES, 1);
    if (f->out > 0) {
      fx_live(f, m);
      fx_mesh(fx_scene, m, FX_GRID_VERTS, ix, FX_GRID_INDICES, 1);
    }
    if (fx_keep(f)) {
      SDL_Texture *was = fx_past_tex;
      fx_past_tex = fx_out; fx_out = was;
      fx_kept(f);
      t = fx_past_tex;
    } else
      t = fx_out;
    /* faintly over the picture, which stays whole */
    SDL_SetTextureAlphaMod(t, (Uint8) (255 * FX_FAINT * f->tunnel_open));
    fx_onto(fx_scene);
    SDL_RenderCopy(renderer, t, NULL, NULL);
    SDL_SetTextureAlphaMod(t, 255);
    t = fx_scene;
  }
  fx_onto(NULL);
  if (f->mirrors_open < 1) SDL_RenderCopy(renderer, t, NULL, NULL);
  if (f->mirrors_open > 0) {
    if (f->turned < 1)
      fx_mesh(t, m, fx_mirrors(f, f->was, m), NULL, 0, f->mirrors_open);
    fx_mesh(t, m, fx_mirrors(f, f->now, m), NULL, 0, f->mirrors_open * f->turned);
  }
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
static unsigned char brush_ix[320 * 200], brush_so[320 * 200];   /* blooms */
static int brush_shown = 0;
extern int paint_pen, paint_burst;
int paint_get(void);
static int ribbons_ready = 0;               /* this frame is the ribbons view's */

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
  if (picture_moves) {
    double x = lx + 0.5, y = ly + 0.5;
    picture_point(sound_view_zoom, sound_view_turn, &x, &y);
    lx = (int) floor(x); ly = (int) floor(y);
  }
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

/* ^F: what bomb shows and hears, one labelled row each on one dark panel */
static void draw_status(void) {
  extern const char *warp_style_name(void);
  extern const char *scope_name(void);
  extern int motion_get(void), vivid_get(void);
  extern const char *glyph_moving_name(void);
  extern int sdl_note_glow, look_bred, symbiote_on;
  extern double symbiote_ms;
  int breed_likes(void); void breed_load(void);
  void bomb_cut_label(char *buf, int n, int vote);
  const analysis_t *a = analysis_get();
  status_row_t rows[STATUS_ROWS];
  status_t s;
  char cut[80] = "";
  int i, n;
  s.fps = fps;
  s.warp = warp_style_name();
  s.shape = scope_name();
  s.motion = motion_get();
  s.colors = !strcmp(sound_patch_name(), "classic") ||
             !strcmp(sound_patch_name(), "bands") ? ""
           : vivid_get() ? "vivid" : "soft";
  s.camera = camera_active;
  s.word = word_active;
  s.moving = glyph_moving_name();
  s.paint = paint_get();
  s.mirrors = picture_fx.folds;
  s.tunnel = picture_fx.tunnel;
  /* the tempo listen mode uses: tapped, else BTrack's, else aubio's,
     else bomb's own kick timing */
  s.tapped = tempo_from_taps;
  s.bpm = tempo_from_taps ? tempo_bpm
        : analysis_btrack_bpm() > 0 ? analysis_btrack_bpm()
        : analysis_bpm() > 0 ? analysis_bpm() : tempo_bpm;
  s.patch = sound_patch_name();
  s.sens = sound_sens;
  s.bass = band_level[BAND_BASS];
  s.mid = band_level[BAND_MID];
  s.high = band_level[BAND_HIGH];
  s.note = sdl_note_glow > 0;
  s.energy = a->intensity;
  s.busy = a->density;
  s.bright = a->brightness;
  s.pitch = a->pitch;
  s.level = sound_level;
  s.peak = max_power;
  s.ambient = min_power;
  s.gain = sound_gain;
  s.autogain = sound_autogain_on;
  s.auto_db = sound_autogain_db();
  breed_load();
  s.likes = breed_likes();
  s.bred = look_bred ? breed_kind_label(look_bred) : "";
  s.under_ms = symbiote_on && look_bred == BK_SYMBIOTE ? symbiote_ms : 0;
  bomb_cut_label(cut, sizeof(cut), 0);
  s.cut = cut;
  n = status_rows(&s, rows);
  dim_rows(0, n * CELL_H + 2);
  for (i = 0; i < n; i++) {
    draw_text(2, 2 + i * CELL_H, rows[i].label, 0xff70a0a0);
    draw_text(2 + 7 * CELL_W, 2 + i * CELL_H, rows[i].text, 0xffe8ffe8);
  }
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
  if (display_fps && !help_visible) draw_status();      /* ^F */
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

/* one stray key must not end a show: esc and ^C only say how */
static void how_to_quit(void) {
#ifdef __APPLE__
  sdl_message("to quit: cmd-Q");
#else
  sdl_message("to quit: ctrl-shift-Q");
#endif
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
      if (s == SDLK_q && (mod & KMOD_CTRL) && (mod & KMOD_SHIFT)) {
        push_key(3);
      } else if (word_entry && !(mod & KMOD_GUI)) {
        word_key(s);
      } else if (mod & KMOD_GUI) {
        /* cmd-q quits, cmd-f / cmd-enter toggle fullscreen */
        if (s == SDLK_q) push_key(3);
        else if (s == SDLK_f || s == SDLK_RETURN) toggle_fullscreen();
      } else if (mod & KMOD_CTRL) {
        /* new controls, on keys bomb doesn't see so they work in every
           organ: ^B bands, ^T tap tempo, ^V colors, ^W webcam, ^P moving pictures,
           ^K mirrors, ^L tunnel, ^D pen, blooms */
        if (s == SDLK_b) sound_cycle_patch();
        else if (s == SDLK_t) sdl_tap_tempo();
        else if (s == SDLK_v) {
          extern void vivid_toggle(void);
          vivid_toggle();
        } else if (s == SDLK_c) how_to_quit();
        else if (s == SDLK_w) glyph_toggle_camera();
        else if (s == SDLK_p) {
          extern void glyph_next_moving(void);
          glyph_next_moving();
        } else if (s == SDLK_k) {
          extern void mirrors_next(void);
          mirrors_next();
        } else if (s == SDLK_d) {
          void paint_next(void);
          paint_next();
        } else if (s == SDLK_l) {
          extern void tunnel_next(void);
          tunnel_next();
        }
        else if (s >= SDLK_a && s <= SDLK_z) push_key(s - SDLK_a + 1);
      } else if (s == SDLK_TAB) {
        word_entry = 1;         /* type a word to use as a glyph */
        word_buf[0] = 0;
        if (sdl_quiet)
          fprintf(stderr, "bomb: type a word (return: use as glyph, esc: cancel)\n");
      } else if (s == SDLK_F12) {
        extern void motion_toggle(void);
        motion_toggle();              /* the picture's slow zoom and sway */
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
        if (rule.rule == rule_iris) {
          bomb_set_rule(rule_garden);
          sdl_message("garden");
        } else if (rule.rule == rule_garden) {
          bomb_set_rule(rule_ribbons);
          sdl_message("ribbons: the sound draws");
        } else {
          bomb_set_rule(rule_iris);   /* the kaleidoscope tunnel */
          sdl_message("iris %dx%d", iris_w, iris_h);
        }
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
        how_to_quit();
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

void sdl_toggle_smooth(void) {
  sdl_smooth = !sdl_smooth;
  sdl_message("%s", sdl_smooth ? "smooth" : "pixels");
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
      double sx = hx + ca * cx - sa * cy, sy = hy + sa * cx + ca * cy, dx, dy;
      if (amp > 0.001) {
        liquid_at(&liquid_now, cx / k, cy / k, &dx, &dy);
        sx += amp * dx;
        sy += amp * dy;
      }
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

static int flush_smooth(void) {
  int x, y;
  if ((!sdl_smooth && !paint_pen) || rule.rule == rule_iris || ribbons_ready || !ensure_hi()) return 0;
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
    if (changed && !picture_scale(fb.p, fb.stride, hi_idx, iris_w, iris_h))
      return 0;
    for (i = 0; i < n; i++) iris_argb[i] = lut[hi_idx[i]];
    ribbons_over(lut, iris_argb, paint_pen, paint_burst);
    paint_burst = 0;
  }
  /* a 320x200 copy for the transitions */
  {
    static int at[320];
    if (!at[319]) for (x = 0; x < 320; x++) at[x] = x * iris_w / 320 + iris_w / 640;
    for (y = 0; y < 200; y++) {
      const Uint32 *row = iris_argb + (y * iris_h / 200 + iris_h / 400) * iris_w;
      for (x = 0; x < 320; x++) last_rgb[y * 320 + x] = row[at[x]];
    }
  }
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
    picture_moves = can_move();
    picture_show(shown);
    SDL_RenderCopy(renderer, overlay_tex, NULL, NULL);
    framelog_mark(FL_DRAW);
    steady_shown(sdl_now());
    SDL_RenderPresent(renderer);
    framelog_mark(FL_SCREEN);
    framelog_frame();
  }
  pump_events();
  framelog_mark(FL_EVENTS);
  return 1;
}

static int flush_iris(void) {
  const unsigned char *src = iris_pixels();
  int i, n = iris_w * iris_h;
  if (ribbons_ready) {                      /* its colors are in iris_argb */
    double a;
    const unsigned char *h = symbiote_reveal(&a);
    if (a > 0.02) {
      int x, y;
      Uint32 k = (Uint32) (a * 0.85 * 256);
      for (y = 0, i = 0; y < iris_h; y++) {
        const unsigned char *q = h + (y * 200 / iris_h) * 320;
        for (x = 0; x < iris_w; x++, i++) {
          Uint32 c = iris_argb[i], d = lut[q[x * 320 / iris_w]];
          iris_argb[i] = 0xff000000u |
            ((((c & 0xff00ff) * (256 - k) + (d & 0xff00ff) * k) >> 8) & 0xff00ff) |
            ((((c & 0xff00) * (256 - k) + (d & 0xff00) * k) >> 8) & 0xff00);
        }
      }
    }
  } else if (rule.rule != rule_iris || !src || !ensure_hi()) return 0;
  else {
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
    ribbons_over(lut, iris_argb, paint_pen, paint_burst);
    paint_burst = 0;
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
  picture_moves = can_move();
  picture_show(iris_tex);
  SDL_RenderCopy(renderer, overlay_tex, NULL, NULL);
  framelog_mark(FL_DRAW);
  steady_shown(sdl_now());
  SDL_RenderPresent(renderer);
  framelog_mark(FL_SCREEN);
  framelog_frame();
  pump_events();
  framelog_mark(FL_EVENTS);
  return 1;
}

double sdl_now(void) {
  return SDL_GetPerformanceCounter() / (double) SDL_GetPerformanceFrequency();
}

/* the display's refresh rate (0 = unknown) and the window's size */
void sdl_display_info(int *hz, int *w, int *h) {
  SDL_DisplayMode d;
  int i = window ? SDL_GetWindowDisplayIndex(window) : -1;
  *hz = i >= 0 && SDL_GetCurrentDisplayMode(i, &d) == 0 ? d.refresh_rate : 0;
  if (window) SDL_GetWindowSize(window, w, h);
}

/* the blooms over the view, at once */
static void brush_over(void) {
  int i, x, y;
  for (y = 0, i = 0; y < 200; y++) {
    u_char *p = fb.p + y * fb.stride;
    for (x = 0; x < 320; x++, i++)
      if (brush_so[i]) {
        int d = brush_ix[i] - p[x], v;
        if (d > 128) d -= 256; else if (d < -128) d += 256;
        v = (p[x] + d * brush_so[i] / 255) & 255;
        p[x] = (u_char) (v ? v : 1);
      }
  }
}

static void flush_frame(void);

void sdl_flush(void) {
  static u_char clean[320 * 200];
  extern int symbiote_on;
  int y, keep = 0;
  brush_shown = !symbiote_on && brush_paint(brush_ix, brush_so, 0);
  /* Iris and ribbons are finer than these marks; the pen's burst does there */
  if (rule.rule == rule_iris || rule.rule == rule_ribbons) brush_shown = 0;
  if (brush_shown && rule.rule != rule_fuse && rule.rule != rule_slip) {
    keep = 1;
    for (y = 0; y < 200; y++) memcpy(clean + y * 320, fb.p + y * fb.stride, 320);
  }
  if (brush_shown) brush_over();
  flush_frame();
  /* the view may not step before the next frame: it gets its picture back,
     so that marks don't pile up */
  if (keep) for (y = 0; y < 200; y++) memcpy(fb.p + y * fb.stride, clean + y * 320, 320);
}

static void flush_frame(void) {
  int x, y;
  framelog_mark(FL_OTHER);
  build_lut();
  ribbons_ready = rule.rule == rule_ribbons && ensure_hi() && ribbons_show(lut, iris_argb);
  /* the sound's shape goes into bomb's own frame, in palette indices, so
     the rug views melt it on their next step */
  {
    /* a symbiote's hidden view, revealed on beats and fading out: each
       pixel pulled toward the hidden view's index the short way round */
    double a;
    const unsigned char *h = symbiote_reveal(&a);
    if (a > 0.02 && rule.rule != rule_iris && !ribbons_ready) {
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
  if (rule.rule != rule_iris && !ribbons_ready) scope_draw(fb.p, fb.stride, scope_heard());
  ghost_begin();
  if (ribbons_ready) {
    for (y = 0; y < 200; y++)
      for (x = 0; x < 320; x++)
        last_rgb[y * 320 + x] = iris_argb[(y * iris_h / 200) * iris_w + x * iris_w / 320];
    ghost_flow();
  } else if (rule.rule == rule_iris) { ghost_keep(); ghost_flow(); }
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
  picture_moves = 0;
  picture_show(texture);
  framelog_mark(FL_DRAW);
  steady_shown(sdl_now());
  SDL_RenderPresent(renderer);
  framelog_mark(FL_SCREEN);
  framelog_frame();
  pump_events();
  framelog_mark(FL_EVENTS);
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

/*
    bomb - automatic interactive visual stimulation
    SDL2 platform layer: window, palette, keyboard, mouse, help screen and
    on-screen text.  audio input is in sdl_audio.c, live glyphs in glyphs.c.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include "defs.h"
#include "sound.h"

#if sdl_bomb

#include <SDL.h>
#include <stdarg.h>
#include <unistd.h>
#include "analysis.h"
#include "sdl_bomb.h"

int mouse_x, mouse_y, mouse_down;
int sdl_fullscreen = 0;
int sdl_scale = 2;

static SDL_Window *window;
static SDL_Renderer *renderer;
static SDL_Texture *texture;
static Uint32 lut[256];
static Uint32 pixels[320 * 200];

#define KB_SIZE 64
static int key_buffer[KB_SIZE];
static int kb0 = 0, kb1 = 0;

extern const unsigned char bomb_font5x8[95][8];
extern double fps;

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

void sdl_message(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(message_text, sizeof(message_text), fmt, ap);
  va_end(ap);
  message_until = SDL_GetTicks() + 3000;
}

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

static void update_mouse(int wx, int wy) {
  float lx, ly;
  SDL_RenderWindowToLogical(renderer, wx, wy, &lx, &ly);
  mouse_x = (int) lx;
  mouse_y = (int) ly;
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
    pixels[i] = 0xff000000 | ((pixels[i] >> 2) & 0x3f3f3f);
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
    int y = help_visible ? 200 - 3 * CELL_H : 1;
    char tempo[24] = "";
    if (tempo_bpm > 0)
      snprintf(tempo, sizeof(tempo), "%3.0f bpm%s", tempo_bpm,
               tempo_from_taps ? " tap" : "");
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
      snprintf(buf, sizeof(buf), "int %d den %d bri %d pit %d %s  sens %+d",
               (int) (9.99 * a->intensity), (int) (9.99 * a->density),
               (int) (9.99 * a->brightness), (int) (9.99 * a->pitch),
               sdl_note_glow ? "*" : " ", sound_sens);
      draw_text(2, y + 2 * CELL_H, buf, 0xff80ff80);
    }
  }
  if (word_entry) {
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
        if (word_entry) {
          if (c >= 32 && c < 127 && n < (int) sizeof(word_buf) - 1) {
            word_buf[n] = c;
            word_buf[n + 1] = 0;
          }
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
      } else if (s == SDLK_RETURN || s == SDLK_KP_ENTER) {
        push_key('\n');         /* ends a typed-in parameter value */
      } else if (s == SDLK_F11) {
        toggle_fullscreen();
      }
      break;
    }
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

void sdl_flush(void) {
  int x, y;
  build_lut();
  for (y = 0; y < 200; y++) {
    u_char *src = fb.p + y * fb.stride;
    Uint32 *dst = pixels + y * 320;
    for (x = 0; x < 320; x++)
      dst[x] = lut[src[x]];
  }
  draw_overlays();
  SDL_UpdateTexture(texture, NULL, pixels, 320 * sizeof(Uint32));
  SDL_RenderClear(renderer);
  SDL_RenderCopy(renderer, texture, NULL, NULL);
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

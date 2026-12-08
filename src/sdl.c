/*
    bomb - automatic interactive visual stimulation
    SDL2 platform layer: window, palette, keyboard, mouse, and audio input.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include "defs.h"
#include "sound.h"

#if sdl_bomb

#include <SDL.h>
#include <unistd.h>

int mouse_x, mouse_y, mouse_down;
int sdl_fullscreen = 0;
int sdl_scale = 2;
char *sdl_sound_device = NULL;  /* -sounddev: substring of input device name */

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

/* audio input level processing (see get_sound) */
static int sound_gain = 0;           /* up/down arrows */
static int sound_level, max_power, min_power;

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
  /* ^F: audio level, peak, bias (ambient level), frame rate, gain */
  if (display_fps) {
    snprintf(buf, sizeof(buf), "%03d %03d %03d %5.1f fps  gain %+d",
             sound_level, max_power, min_power, fps, sound_gain);
    if (!help_visible) dim_rows(0, CELL_H);
    draw_text(2, help_visible ? 200 - 2 * CELL_H : 1, buf, 0xff80ff80);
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
        if ('?' == c) sdl_toggle_help();
        else if (c >= 32 && c < 127) push_key(c);
      }
      break;
    case SDL_KEYDOWN: {
      SDL_Keycode s = e.key.keysym.sym;
      Uint16 mod = e.key.keysym.mod;
      if (mod & KMOD_GUI) {
        /* cmd-q quits, cmd-f / cmd-enter toggle fullscreen */
        if (s == SDLK_q) push_key(3);
        else if (s == SDLK_f || s == SDLK_RETURN) toggle_fullscreen();
      } else if (mod & KMOD_CTRL) {
        if (s >= SDLK_a && s <= SDLK_z) push_key(s - SDLK_a + 1);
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

void sdl_set_cmap(int first, int n, int *cmap) {
  int i;
  for (i = first; i < first + n && i < 256; i++)
    lut[i] = 0xff000000 | ((cmap[3*i] & 255) << 16)
           | ((cmap[3*i+1] & 255) << 8) | (cmap[3*i+2] & 255);
}

void sdl_flush(void) {
  int x, y;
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

/* ---- audio input ---------------------------------------------------- */

#define SND_BUF_SIZE 0x10000
static unsigned char snd_ring[SND_BUF_SIZE + 512];
unsigned char *bomb_sound_buf = snd_ring;
int sound_buf_last = 0;
int sound_buf_end = SND_BUF_SIZE;
static Sint16 snd_ring16[SND_BUF_SIZE];   /* full-resolution samples */
static volatile int snd_write_pos = 0;
static SDL_AudioDeviceID snd_dev = 0;

/* capture 16-bit samples so quiet inputs survive until the gain is
   applied; bomb_sound_buf keeps an unsigned 8-bit copy for the rules */
static void snd_callback(void *userdata, Uint8 *stream, int len) {
  Sint16 *in = (Sint16 *) stream;
  int i, n = len / 2, p = snd_write_pos;
  for (i = 0; i < n; i++) {
    snd_ring16[p] = in[i];
    snd_ring[p] = (unsigned char) ((in[i] >> 8) + 128);
    p = (p + 1) % SND_BUF_SIZE;
  }
  snd_write_pos = p;
}

void init_sound() {
  SDL_AudioSpec want, have;
  sound_present = 0;
  memset(snd_ring, 128, sizeof(snd_ring));
  if (nosound) return;
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
    fprintf(stderr, "audio init failed (%s), disabling sound input.\n",
            SDL_GetError());
    return;
  }
  SDL_zero(want);
  want.freq = 44100;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 1024;
  want.callback = snd_callback;
  {
    /* pick the input device: -sounddev substring match, else system default */
    const char *name = NULL;
    int i, n = SDL_GetNumAudioDevices(1);
    if (sdl_sound_device) {
      for (i = 0; i < n; i++) {
        const char *d = SDL_GetAudioDeviceName(i, 1);
        if (d && SDL_strcasestr(d, sdl_sound_device)) { name = d; break; }
      }
      if (!name) {
        fprintf(stderr, "no audio input matching \"%s\". available:\n",
                sdl_sound_device);
        for (i = 0; i < n; i++)
          fprintf(stderr, "  %s\n", SDL_GetAudioDeviceName(i, 1));
        return;
      }
    }
    snd_dev = SDL_OpenAudioDevice(name, 1, &want, &have, 0);
    if (snd_dev)
      printf("sound input: %s\n", name ? name : "system default");
  }
  if (!snd_dev) {
    fprintf(stderr, "no audio input (%s), disabling sound input.\n",
            SDL_GetError());
    return;
  }
  SDL_PauseAudioDevice(snd_dev, 0);
  sound_present = 1;
}

#define power_history_len 50

/* returns the input level above the recent minimum (the ambient level),
   scaled by 1.2^gain.  this follows the windows version. */
int get_sound() {
  static int last = 0;
  static int power_history[power_history_len];
  static int power_index = 0;
  int i, n, pos, level;
  double s2 = 0;
  if (!sound_present) return 0;
  SDL_LockAudioDevice(snd_dev);
  pos = snd_write_pos;
  SDL_UnlockAudioDevice(snd_dev);
  n = pos - last;
  if (n < 0) n += SND_BUF_SIZE;
  if (0 == n) return sound_level;
  for (i = 0; i < n; i++) {
    /* in 8-bit units, so levels stay on the original 0..128 scale */
    double s = snd_ring16[(last + i) % SND_BUF_SIZE] / 256.0;
    s2 += s * s;
  }
  last = pos;
  sound_buf_last = pos;
  level = (int) (pow(1.2, (double) sound_gain) * sqrt(s2 / n));

  power_history[power_index++] = level;
  if (power_history_len == power_index) power_index = 0;
  max_power = 0;
  min_power = level;
  for (i = 0; i < power_history_len; i++) {
    if (power_history[i] > max_power) max_power = power_history[i];
    if (power_history[i] < min_power) min_power = power_history[i];
  }
  sound_level = level - min_power;
  max_power -= min_power;
  return sound_level;
}

void exit_sound() {
  if (snd_dev) SDL_CloseAudioDevice(snd_dev);
  snd_dev = 0;
}

#endif /* sdl_bomb */

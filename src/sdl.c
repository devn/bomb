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
    if (0 == access(buf, R_OK)) chdir(base);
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
        if (c >= 32 && c < 127) push_key(c);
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
      } else if (s == SDLK_ESCAPE) {
        push_key(27);
      } else if (s == SDLK_F1) {
        push_key('?');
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
  static int last_fps_shown = -1;
  for (y = 0; y < 200; y++) {
    u_char *src = fb.p + y * fb.stride;
    Uint32 *dst = pixels + y * 320;
    for (x = 0; x < 320; x++)
      dst[x] = lut[src[x]];
  }
  SDL_UpdateTexture(texture, NULL, pixels, 320 * sizeof(Uint32));
  SDL_RenderClear(renderer);
  SDL_RenderCopy(renderer, texture, NULL, NULL);
  SDL_RenderPresent(renderer);

  /* ^F toggles the frame rate display; show it in the title bar */
  if (display_fps) {
    char title[status_string_length + 16];
    snprintf(title, sizeof(title), "bomb  %.*s", status_string_length,
             status_string);
    SDL_SetWindowTitle(window, title);
    last_fps_shown = 1;
  } else if (last_fps_shown) {
    SDL_SetWindowTitle(window, "bomb");
    last_fps_shown = 0;
  }
  pump_events();
}

void sdl_display_manual(void) {
  char buf[1000];
  FILE *f;
  snprintf(buf, sizeof(buf), "%smanual.txt", DATA_DIR);
  f = fopen(buf, "r");
  if (!f) { perror(buf); return; }
  while (fgets(buf, sizeof(buf), f)) fputs(buf, stdout);
  fclose(f);
  fflush(stdout);
}

/* ---- audio input ---------------------------------------------------- */

#define SND_BUF_SIZE 0x10000
static unsigned char snd_ring[SND_BUF_SIZE + 512];
unsigned char *bomb_sound_buf = snd_ring;
int sound_buf_last = 0;
int sound_buf_end = SND_BUF_SIZE;
static volatile int snd_write_pos = 0;
static SDL_AudioDeviceID snd_dev = 0;

static void snd_callback(void *userdata, Uint8 *stream, int len) {
  int i, p = snd_write_pos;
  for (i = 0; i < len; i++) {
    snd_ring[p] = stream[i];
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
  want.format = AUDIO_U8;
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

int get_sound() {
  static int last = 0;
  int i, n, pos;
  double s2 = 0;
  if (!sound_present) return 0;
  SDL_LockAudioDevice(snd_dev);
  pos = snd_write_pos;
  SDL_UnlockAudioDevice(snd_dev);
  n = pos - last;
  if (n < 0) n += SND_BUF_SIZE;
  if (0 == n) return 0;
  for (i = 0; i < n; i++) {
    int s = ((int) snd_ring[(last + i) % SND_BUF_SIZE]) - 128;
    s2 += s * s;
  }
  last = pos;
  sound_buf_last = pos;
  return (int) sqrt(s2 / n);
}

void exit_sound() {
  if (snd_dev) SDL_CloseAudioDevice(snd_dev);
  snd_dev = 0;
}

#endif /* sdl_bomb */

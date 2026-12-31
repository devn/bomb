/* see snap.h */
#include <stdio.h>
#include <stdlib.h>
#include "snap.h"

static char path[300];
static int left = 0;            /* still to take */
static Uint32 due;

void snap_start(const char *base) {
  snprintf(path, sizeof path, "%s", base);
  left = SNAP_N;
}

static void save(SDL_Renderer *r, const char *name) {
  int w, h, sw, sh, x, y;
  Uint32 *all;
  SDL_Surface *s;
  if (SDL_GetRendererOutputSize(r, &w, &h) || w < 1 || h < 1) return;
  sw = w > SNAP_WIDTH ? SNAP_WIDTH : w;
  sh = h * sw / w > 0 ? h * sw / w : 1;
  all = malloc((size_t) w * h * 4);
  s = SDL_CreateRGBSurfaceWithFormat(0, sw, sh, 24, SDL_PIXELFORMAT_BGR24);
  if (all && s) {
    SDL_Rect full;
    int lw, lh;
    full.x = full.y = 0; full.w = w; full.h = h;
    SDL_RenderGetLogicalSize(r, &lw, &lh);
    if (lw) SDL_RenderSetLogicalSize(r, 0, 0);      /* whole window, borders too */
    if (!SDL_RenderReadPixels(r, &full, SDL_PIXELFORMAT_ARGB8888, all, w * 4)) {
      for (y = 0; y < sh; y++) {
        Uint8 *to = (Uint8 *) s->pixels + y * s->pitch;
        for (x = 0; x < sw; x++) {
          Uint32 c = all[(size_t) (y * h / sh) * w + x * w / sw];
          *to++ = c; *to++ = c >> 8; *to++ = c >> 16;
        }
      }
      if (SDL_SaveBMP(s, name)) fprintf(stderr, "%s: %s\n", name, SDL_GetError());
    }
    if (lw) SDL_RenderSetLogicalSize(r, lw, lh);
  }
  SDL_FreeSurface(s);
  free(all);
}

void snap_frame(SDL_Renderer *r, Uint32 now) {
  char name[320];
  if (!left || (left < SNAP_N && (Sint32) (now - due) < 0)) return;
  snprintf(name, sizeof name, "%s-%d.bmp", path, SNAP_N - left + 1);
  left--;
  due = now + SNAP_MS;
  save(r, name);
}

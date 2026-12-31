/* tests for snap.c, on a renderer without a window */
#include "../snap.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int there(const char *name) { return !access(name, F_OK); }

int main(void) {
  char dir[] = "/tmp/bomb_snap_XXXXXX";
  SDL_Surface *win = SDL_CreateRGBSurfaceWithFormat(0, 1600, 1000, 32, SDL_PIXELFORMAT_ARGB8888);
  SDL_Renderer *r = SDL_CreateSoftwareRenderer(win);
  SDL_Surface *file, *got;
  SDL_Rect right;
  Uint8 *p;
  int lw, lh;
  assert(mkdtemp(dir) && !chdir(dir));
  assert(r);
  SDL_RenderSetLogicalSize(r, 320, 200);
  SDL_SetRenderDrawColor(r, 200, 10, 30, 255);
  SDL_RenderClear(r);
  right.x = 160; right.y = 0; right.w = 160; right.h = 200;
  SDL_SetRenderDrawColor(r, 5, 90, 250, 255);
  SDL_RenderFillRect(r, &right);

  snap_frame(r, 50);                      /* nothing asked for */
  assert(!there("a-1.bmp"));
  snap_start("a");
  snap_frame(r, 100);
  assert(there("a-1.bmp") && !there("a-2.bmp"));
  snap_frame(r, 100 + SNAP_MS - 1);
  assert(!there("a-2.bmp"));
  snap_frame(r, 100 + SNAP_MS);
  assert(there("a-2.bmp") && !there("a-3.bmp"));
  snap_frame(r, 100 + 2 * SNAP_MS);
  snap_frame(r, 100 + 9 * SNAP_MS);
  assert(there("a-3.bmp") && !there("a-4.bmp"));

  /* small, the right colors, the right way round; the renderer as it was */
  assert((file = SDL_LoadBMP("a-1.bmp")));
  got = SDL_ConvertSurfaceFormat(file, SDL_PIXELFORMAT_BGR24, 0);
  assert(got && got->w == SNAP_WIDTH && got->h == 400);
  p = (Uint8 *) got->pixels + 200 * got->pitch;
  assert(p[30 * 3] == 30 && p[30 * 3 + 1] == 10 && p[30 * 3 + 2] == 200);
  assert(p[600 * 3] == 250 && p[600 * 3 + 1] == 90 && p[600 * 3 + 2] == 5);
  SDL_RenderGetLogicalSize(r, &lw, &lh);
  assert(lw == 320 && lh == 200);

  SDL_FreeSurface(file);
  SDL_FreeSurface(got);
  SDL_DestroyRenderer(r);
  SDL_FreeSurface(win);
  unlink("a-1.bmp"); unlink("a-2.bmp"); unlink("a-3.bmp");
  assert(!chdir("/"));
  rmdir(dir);
  puts("PASS snap");
  return 0;
}

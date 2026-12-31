/* tests for fuse.c: its pictures don't flicker, and new ones keep coming */
#include "../fuse.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- stand-ins: each slot holds a flat picture, of its own brightness ---- */
int scramble = 0, current_image = 0;
Image global_images[N_RAM_IMAGES], global_images_small[N_RAM_IMAGES];
static int next_file = 100, live = -1;
int glyph_live_slot(void) { return live; }
int random_byte(void) { return rand() & 255; }
int seq_next_image(int *seq) { return ++next_file; }
int iclamp(int a, int b) { a %= b; return a < 0 ? a + b : a; }
Image *image_random_tile(Image *image, Image *of, int size) {
  *image = *of; image->width = image->height = size; return image;
}
void image8_match2(image8_t *pattern, Image *match, Image *images,
                   Image *small, int nimages, int ncoarse, int ntries) {
  *match = images[0]; match->width = match->height = TILE_SIZE;
}
static void flat(int slot, int v) {
  int i;
  for (i = 0; i < 100 * 80; i++) {
    Pixel p; p.r = p.g = p.b = v;
    global_images[slot].pixels[i] = p;
  }
}
void file_to_image(int file, int slot) { flat(slot, file); }
void rotate_images(void) {
  Image last = global_images[N_RAM_IMAGES - 1];
  memmove(global_images + 1, global_images, (N_RAM_IMAGES - 1) * sizeof last);
  global_images[0] = last;
}
void image8_blit(Image *from, image8_t *to) {
  int x, y;
  assert(from->width == to->width && from->height == to->height);
  for (y = 0; y < to->height; y++)
    for (x = 0; x < to->width; x++)
      to->p[y * to->stride + x] = from->pixels[y * from->stride + x].r;
}

static unsigned char screen[200][320], was[200][320];

static void start(rule_t *r, int mode, int window) {
  int i;
  memset(r, 0, sizeof *r);
  r->drift = mode; r->image_window_size = window; r->bsize = 40;
  for (i = 0; i < N_RAM_IMAGES; i++) {
    if (!global_images[i].pixels)
      global_images[i].pixels = malloc(100 * 80 * sizeof(Pixel));
    global_images[i].width = global_images[i].stride = 100;
    global_images[i].height = 80;
    flat(i, 10 + i);
  }
  memset(screen, 0, sizeof screen);
}

static image8_t screen8(void) {
  image8_t fb;
  fb.p = &screen[0][0]; fb.width = fb.stride = 320; fb.height = 200;
  return fb;
}

/* however few pictures there are, the screen only changes when one comes in */
static void test_steady(void) {
  rule_t r;
  image8_t fb = screen8();
  int mode, window, i;
  for (mode = 2; mode <= 3; mode++)
    for (window = 2; window <= 6; window++) {
      start(&r, mode, window);
      step_rule_fuse(0, &r, &fb);
      memcpy(was, screen, sizeof was);
      for (i = 1; i < 60; i++) {
        step_rule_fuse(i, &r, &fb);
        assert(!memcmp(was, screen, sizeof was));
      }
      fuse_next_picture(&r);
      step_rule_fuse(i, &r, &fb);
      assert(memcmp(was, screen, sizeof was));
    }
  puts("PASS fuse_steady");
}

/* with a beat about one a second, without about one in three; none early */
static void test_new_ones(void) {
  int i, n = 0, beats = 0;
  fuse_due(0, 0);
  for (i = 1; i <= 60 * 30; i++) {
    if (i % 30 == 0) beats++;           /* two a second */
    n += fuse_due(i / 60.0, beats);
  }
  assert(n >= 25 && n <= 31);
  for (n = 0; i <= 60 * 60; i++) n += fuse_due(i / 60.0, beats);
  assert(n >= 8 && n <= 11);
  puts("PASS fuse_new_ones");
}

/* the camera or a word shows, whatever slot it is in */
static void test_live_on_top(void) {
  rule_t r;
  image8_t fb = screen8();
  int mode;
  for (mode = 2; mode <= 3; mode++) {
    start(&r, mode, 2);
    live = 7;
    flat(7, 250);
    step_rule_fuse(0, &r, &fb);
    assert(screen[100][160] == 250);
    live = -1;
  }
  puts("PASS fuse_live_on_top");
}

int main(void) {
  test_steady();
  test_new_ones();
  test_live_on_top();
  return 0;
}

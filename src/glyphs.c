/*
    bomb - automatic interactive visual stimulation
    SDL version: live camera frames and typed words as glyph images.

    The image modes (image rug on 's', fuse on 'F') use glyph images from
    suck/, held in global_images[].  This file writes other pictures into
    those slots: frames from a camera (^W) and words typed after pressing
    tab.  Brightness is what drives the image modes, so both are made
    bright-on-dark and high contrast, like the bundled glyphs.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include "defs.h"
#include "bomb.h"
#include "image.h"
#include "image_db.h"

#if sdl_bomb

#include <SDL.h>
#include "sdl_bomb.h"

int camera_active = 0;
char *sdl_camera_device = NULL;

void drive_with_image(int image_num);
void image_filter_down(Image *from, Image *to);
extern const unsigned char bomb_font5x8[95][8];

/* camera frames and rendered words are this size */
#define GW 320
#define GH 200

/* put an 8-bit grayscale picture into glyph slot image_num */
static void glyph_from_gray(int image_num, const unsigned char *g,
                            int w, int h) {
  Image *im = &global_images[image_num];
  Image *sm = &global_images_small[image_num];
  int i;
  if (NULL == image_allocate(im, w, h)) return;
  for (i = 0; i < w * h; i++) {
    Pixel p;
    p.r = p.g = p.b = g[i];
    p.a = 255;
    im->pixels[i] = p;
  }
  if (NULL == image_allocate(sm, w / SMALL_FACTOR, h / SMALL_FACTOR)) return;
  image_filter_down(im, sm);
}

static int in_image_mode(void) {
  return rule.rule == rule_rug_image || rule.rule == rule_fuse;
}

/* show glyph slot n: drive the image rug, switching to it if needed */
static void show_glyph(int n) {
  current_image = n;
  if (!in_image_mode())
    rule.rule = rule_rug_image;
  drive_with_image(n);
}

/* ---- typed words ---------------------------------------------------- */

/* split text into at most 3 lines, breaking at spaces, to make the
   letters as large as possible.  returns the number of lines. */
static int wrap(const char *text, char lines[3][40], int *longest) {
  int n = strlen(text), best_lines = 1, best_len = n, nl, i;
  /* try 1, 2 and 3 lines; pick the one with the biggest letters */
  double best_scale = 0;
  char tmp[3][40];
  for (nl = 1; nl <= 3; nl++) {
    int target = (n + nl - 1) / nl, line = 0, len = 0, maxlen = 0;
    const char *p = text;
    memset(tmp, 0, sizeof(tmp));
    while (*p && line < nl) {
      const char *sp = strchr(p, ' ');
      int wl = sp ? (int) (sp - p) : (int) strlen(p);
      if (len && len + 1 + wl > target && line < nl - 1) {
        line++;
        len = 0;
      }
      if (len) tmp[line][len++] = ' ';
      for (i = 0; i < wl && len < 39; i++) tmp[line][len++] = p[i];
      if (len > maxlen) maxlen = len;
      p += wl;
      while (*p == ' ') p++;
    }
    if (*p) continue;  /* didn't fit */
    {
      double sx = (double) (GW - 16) / (6 * maxlen);
      double sy = (double) (GH - 16) / (10 * (line + 1));
      double sc = sx < sy ? sx : sy;
      if (sc > best_scale + 0.01) {
        best_scale = sc;
        best_lines = line + 1;
        best_len = maxlen;
        memcpy(lines, tmp, sizeof(tmp));
      }
    }
  }
  *longest = best_len;
  return best_lines;
}

/* draw text with the 5x8 font, scaled, white on black, then soften it so
   the big square pixels melt smoothly */
static void render_word(const char *text, unsigned char *g) {
  char lines[3][40];
  static unsigned char tmp[GW * GH];
  int longest, nlines = wrap(text, lines, &longest);
  int scale, l, x, y, pass;
  int sx, sy;
  memset(g, 0, GW * GH);
  if (longest < 1) return;
  sx = (GW - 16) / (6 * longest);
  sy = (GH - 16) / (10 * nlines);
  scale = sx < sy ? sx : sy;
  if (scale < 1) scale = 1;
  for (l = 0; l < nlines; l++) {
    int len = strlen(lines[l]);
    int x0 = (GW - (6 * len - 1) * scale) / 2;
    int y0 = (GH - (10 * nlines - 2) * scale) / 2 + 10 * scale * l;
    int c;
    for (c = 0; c < len; c++) {
      int ch = (unsigned char) lines[l][c], r, b;
      if (ch < 32 || ch > 126) ch = '?';
      for (r = 0; r < 8; r++)
        for (b = 0; b < 5; b++)
          if (bomb_font5x8[ch - 32][r] & (0x10 >> b))
            for (y = 0; y < scale; y++)
              for (x = 0; x < scale; x++) {
                int px = x0 + (c * 6 + b) * scale + x;
                int py = y0 + r * scale + y;
                if (px >= 0 && px < GW && py >= 0 && py < GH)
                  g[py * GW + px] = 255;
              }
    }
  }
  /* soften: a few passes of a 3x3 box blur, scaled to the letter size */
  for (pass = 0; pass < scale / 3 + 1; pass++) {
    memcpy(tmp, g, GW * GH);
    for (y = 1; y < GH - 1; y++)
      for (x = 1; x < GW - 1; x++) {
        int s = 0, dx, dy;
        for (dy = -1; dy <= 1; dy++)
          for (dx = -1; dx <= 1; dx++)
            s += tmp[(y + dy) * GW + x + dx];
        g[y * GW + x] = s / 9;
      }
  }
}

void glyph_set_word(const char *text) {
  static unsigned char g[GW * GH];
  int slot = iclamp(current_image, N_RAM_IMAGES);
  if (camera_active) glyph_toggle_camera();   /* the word replaces it */
  render_word(text, g);
  glyph_from_gray(slot, g, GW, GH);
  show_glyph(slot);
  sdl_message("glyph: %s", text);
}

/* ---- camera --------------------------------------------------------- */

static int camera_slot = 0;
static int camera_frames = 0;

void glyph_toggle_camera(void) {
  char name[80], err[160];
  if (camera_active) {
    camera_close();
    camera_active = 0;
    sdl_message("camera off");
    return;
  }
  if (!camera_open(sdl_camera_device, name, sizeof(name), err, sizeof(err))) {
    sdl_message("camera: %s", err);
    fprintf(stderr, "camera: %s\n", err);
    return;
  }
  camera_active = 1;
  camera_frames = 0;
  camera_slot = iclamp(current_image, N_RAM_IMAGES);
  sdl_message("camera: %s", name);
  printf("camera: %s\n", name);
}

/* stretch the frame to full range, then a contrast curve, so it reads
   like the bundled glyphs */
static void camera_levels(unsigned char *g, int n) {
  int hist[256] = {0}, i, lo = 0, hi = 255, c;
  for (i = 0; i < n; i++) hist[g[i]]++;
  for (c = 0, i = 0; i < 256 && c < n / 50; i++) c += hist[i];
  lo = i;
  for (c = 0, i = 255; i >= 0 && c < n / 50; i--) c += hist[i];
  hi = i;
  if (hi <= lo) hi = lo + 1;
  for (i = 0; i < n; i++) {
    double v = (g[i] - lo) / (double) (hi - lo);
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    v = v * v * (3 - 2 * v);          /* smoothstep: more contrast */
    g[i] = (unsigned char) (255 * v);
  }
}

void glyph_frame(int frame) {
  static unsigned char g[GW * GH];
  if (!camera_active) return;
  if (!camera_grab(g, GW, GH)) return;
  camera_levels(g, GW * GH);
  glyph_from_gray(camera_slot, g, GW, GH);
  /* switch to the image rug on the first frame; afterwards follow
     whatever mode bomb is in, driving the image rug when it is showing */
  if (0 == camera_frames++)
    show_glyph(camera_slot);
  else if (rule.rule == rule_rug_image &&
           iclamp(current_image, N_RAM_IMAGES) == camera_slot)
    drive_with_image(camera_slot);
}

#endif /* sdl_bomb */

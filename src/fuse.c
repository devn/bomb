/*
    bomb - automatic interactive visual stimulation
    Copyright (C) 1994  Scott Draves <spot@cs.cmu.edu>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
*/

static char *fuse_c_id = "@(#) $Id: fuse.c,v 1.1.1.1 2002/12/08 20:49:48 spotspot Exp $";

#include "defs.h"
#include "image.h"
#include "image_db.h"
#include "match.h"
#include "bomb.h"
#include "views.h"
#include "glyphs.h"

#define MAX_ORDER 1000

#define FR R8b

#define nclimbers 200
struct {
   Image src;
   image8_t dst;
   int score;
} tiles[nclimbers];
int tiles_ready = 0;
int current_climber = 0;

/* ---- the pictures' spots, and new pictures ---- */

static double spots[N_RAM_IMAGES][2];	/* 0..1 of the room there is */
static int have_spots = 0;

static void new_spot(int i)
{
   spots[i][0] = (FR%256) / 255.0;
   spots[i][1] = (FR%256) / 255.0;
}

static double *spot(int i)
{
   int j;
   if (!have_spots)
      for (j = 0; j < N_RAM_IMAGES; j++) new_spot(j);
   have_spots = 1;
   return spots[i];
}

/* all of a picture, or its middle if it is bigger than the screen */
static void paste(int slot, image8_t *fb, double fx, double fy)
{
   Image src = global_images[slot];
   image8_t dst = *fb;
   if (dst.width < src.width) {
      src.pixels += (src.width - dst.width) / 2;
      src.width = dst.width;
   } else {
      dst.p += (int) ((dst.width - src.width) * fx);
      dst.width = src.width;
   }
   if (dst.height < src.height) {
      src.pixels += src.stride * ((src.height - dst.height) / 2);
      src.height = dst.height;
   } else {
      dst.p += dst.stride * (int) ((dst.height - src.height) * fy);
      dst.height = src.height;
   }
   image8_blit(&src, &dst);
}

/* a new one comes in at the bottom, and the others move up */
void fuse_next_picture(rule_t *p)
{
   int i;
   rotate_images();
   file_to_image(seq_next_image(p->seq), 0);
   spot(0);
   for (i = N_RAM_IMAGES - 1; i > 0; i--) {
      spots[i][0] = spots[i-1][0];
      spots[i][1] = spots[i-1][1];
   }
   new_spot(0);
}

/* is it time for one, in a look that doesn't set its own pace
   (fastflip_rate 0)?  on a beat, a second or more after the last, or else
   after three */
int fuse_due(double now, int beats)
{
   static double last = 0;
   static int last_beats = 0;
   int beat = beats != last_beats;
   last_beats = beats;
   if (now < last) last = now;
   if (now - last < (beat ? 0.95 : 3)) return 0;
   last = now;
   return 1;
}

void step_rule_fuse(int frame, rule_t *p, image8_t *fb)
{
   int i;
   image8_t dest = *fb;
   static int order = 0;
   int bsize;
   int dr = iclamp(p->drift, fuse_ndrifts);

   if (scramble) {
     dr = 0;
     scramble--;
   }

   switch (dr) {
    case 0:
      bsize = p->bsize;
      /* bsize = TILE_SIZE; */
      /* bsize can come from a mouse click (up to 319), so keep the
	 rectangle inside the screen */
      if (bsize > fb->height - 1) bsize = fb->height - 1;
      if (bsize < 1) bsize = 1;
      dest.width = bsize;
      dest.height = bsize;

      for (i = 0; i < 100; i++) {
	 int dest_x = FR%(fb->width - bsize);
	 int dest_y = FR%(fb->height - bsize);
	 Image *src_img =
	    &global_images[iclamp(R, p->image_window_size)];
	 Image src_rect;
	 image_random_tile(&src_rect, src_img, bsize);
	 dest.p = fb->p + fb->stride * dest_y + dest_x;
	 image8_blit(&src_rect, &dest);
      }
      order = (int)(0.8 * order);
      break;
    case 1:
      if (1) {
	int ntries;
	int tuner;
	int nb;
	
	bsize = TILE_SIZE;
	dest.width = bsize;
	dest.height = bsize;

	tuner = p->search_time;
	if (tuner < 0)
	  tuner = 0;
	else if (tuner > 10)
	  tuner = 10;
	p->search_time = tuner;

	ntries = 1 + (int)(order/10 * pow(1.5, tuner));
	nb = 500/ntries;
	if (nb < 1) nb = 1;
#if 0
	printf("ntries=%d nb=%d\n", ntries, nb);
#endif
	for (i = 0; i < nb; i++) {
	  int dest_x, dest_y;
	  Image match;
	  order++;
	  if (order > MAX_ORDER)
	    order = MAX_ORDER;

	  dest_x = FR%(fb->width - bsize);
	  dest_y = FR%(fb->height - bsize);
	  dest.p = fb->p + dest_x + dest_y * fb->stride;

	  image8_match2(&dest, &match,
			global_images, global_images_small,
			p->image_window_size,
			1 + ntries/(SMALL_FACTOR * SMALL_FACTOR), ntries);
	  image8_blit(&match, &dest);
	}
      }
      break;

      /*
    case 2:
      bsize = p->bsize;
      if (!tiles_ready) {
	 int i;
	 for (i = 0; i < nclimbers; i++) {
	    int dest_x, dest_y;
	    Image *src_img =
	       &global_images[iclamp(R, p->image_window_size)];
	    image_random_tile(&tiles[i].src, src_img, bsize);

	    dest_x = FR%(fb->width - bsize);
	    dest_y = FR%(fb->height - bsize);
	    tiles[i].dst.stride = fb->stride;
	    tiles[i].dst.width = bsize;
	    tiles[i].dst.height = bsize;
	    tiles[i].dst.p = fb->p + fb->stride * dest_y + dest_x;
	 }
	 tiles_ready = 1;
      }
      if (1) {
	 int i;
	 int last = current_climber + 2;
	 for (i = current_climber; i < last; i++) {
	    int j = i%nclimbers;
	    if (image8_climb(&tiles[j].dst, &tiles[j].src)) {
	       int dest_x, dest_y;
	       dest_x = FR%(fb->width - bsize);
	       dest_y = FR%(fb->height - bsize);
	       dest.p = fb->p + dest_x + dest_y * fb->stride;
	    }
	 }
	 for (i = current_climber; i < last; i++) {
	    int j = i%nclimbers;
	    image8_blit(&tiles[j].src, &tiles[j].dst);
	 }
	 current_climber = last;
      }
      break;
      */
    case 2:			/* whole pictures, in the middle */
    case 3:			/* or each at a spot of its own */
      {
	 int n = iclamp(p->image_window_size - 1, N_RAM_IMAGES) + 1;
	 int live = glyph_live_slot();
	 /* always in the same order: the last is on top, and if that
	    changed each step the screen would flicker */
	 for (i = 0; i < n; i++)
	    if (i != live) {
	       if (dr == 2) paste(i, fb, 0.5, 0.5);
	       else paste(i, fb, spot(i)[0], spot(i)[1]);
	    }
	 if (live >= 0) paste(live, fb, 0.5, 0.5);
	 order = MAX_ORDER;
      }
      break;
   }
}

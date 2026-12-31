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

static char *bomb_c_id = "@(#) $Id: bomb.c,v 1.1.1.1 2002/12/08 20:49:40 spotspot Exp $";

#include "defs.h"
#include "framelog.h"
#include "steady.h"
#include "fade.h"
#include "chance.h"
#include "image.h"
#include "image_db.h"
#include "bomb.h"
#if sdl_bomb
#include "tune.h"
#include "breed.h"
#include "board_map.h"
#include "sdl_bomb.h"
#include "cut.h"
#include "pace.h"
extern int look_bred;
int bomb_breed(int from_key);
extern int chimera_on;
static int chimera_section, chimera_frame0;
#endif
#include "match.h"
#include "sound.h"

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

int randomstart=0;

#if !win_bomb

/* begin caolan */
#ifdef HAVE_XSHM_EXTENSION
#include "xshm.h"
#endif /* HAVE_XSHM_EXTENSION */

#if xws_bomb
#include "vroot.h"
#endif

int dest_x;		/*offset from left of offscreen image to onscreen image*/
int dest_y;		/*offset from top of offscreen image to onscreen image*/
int use_root=0; /*display in root flag*/
int pix_rep=d_pix_rep;	/*glue to original pix_rep mechanism*/
int multiply=-1; /*magnification factor*/
int do_tile=0; /*whether to tile the 320x200 image into the window*/
int notiles=0; /*no of tiles*/
int fullscreen=0; /*if the tiles cover the screen, then we can use a background pixmap to smooth expose events*/
int nobackpixmap=0; /*flag if to use a backing pixmap*/
int use_shm=1; /*use shared memory*/
char *progname="bomb"; /*keep the xshm.c file happy*/
int nosound=0; /* on linux, disable sound input, do not even take sound device */

int windowid;
int use_windowid;

#ifdef HAVE_XSHM_EXTENSION
  XShmSegmentInfo shm_info;
#endif

/* end caolan */
#endif

#if win_bomb
int bomb_exit_flag;
#endif


board_t board[2];
board_t board2[2];
board_t board3[2];
int dbuf=0;
int remap[max_heat]; /* > largest possible mask */
int p1 = 0;

int auto_mode = 0;
int auto_rule = 0;
int delayed_fill = 0;

char status_string[status_string_length];

char *hidden_ai;

   int key;
   int frame = 0;
   double timer = 500;
   int overdrive_speed = 20;
   int dtime = 1;
   int flipper, flipper2;
   int param = 0;
   int curs = 0;
   int *gparam;
   int old_rule;
   int pulse = 0;
   int pulse_driver = 0;
   int periodic_write = 0;
   int cmap_changed = 0;
   int image_rate = 0; 	/* should be in rule struct */
   int image_dst = 0;
   int rule_lock = 0;
   int pop_back = 0, back_to;
   int permuting = 0;
   double delay = 0.0;
   int kbd_mode = 0;
   int stabilize_fps;
   int display_fps = 0;
   int rule_mask = -1;
   int last_clear = 0;
   int fastflip = 0;
int scramble = 0;

int keyboard_enabled = 1;

double fps;

/* for colormap changes */
static u_char target_cmap[256][3];
int current_cmap[256 * 3];
#define SET_TARGET_PALETTE(x, r, g, b) \
	target_cmap[x][0] = r; \
	target_cmap[x][1] = g; \
	target_cmap[x][2] = b


cmap_t cmap;
fill_t fill2;
rule_t rule;

int nrecords = 0;
FILE *recording = NULL;

image8_t fb;

int masks[max_heat];


#if use_quicktime
quicktime_t *qt_file;
#endif

#if mac_bomb && !use_sioux
#include <console.h>
short InstallConsole(short fd){return 0;}
void RemoveConsole(void){}
long WriteCharsToConsole(char *buffer, long n){return 0;}
long ReadCharsFromConsole(char *buffer, long n){return 0;}
#endif


#if xws_bomb && vga_bomb
int running_x;
#endif

#if (xws_bomb|ogl_bomb)
Display *disp;
Visual *visual;
int fb_bpp;
Window win;
Colormap xws_cmap;
int depth;
int *xws_lut;
#if xws_bomb
GC gc;
XImage *xws_image=NULL;
char *image_buf;
#endif
#endif

#if mac_bomb
#include <AppleEvents.h>
#include <Types.h>
#include <Resources.h>
#include <QuickDraw.h>
#include <Fonts.h>
#include <Events.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#include <Desk.h>
#include <ToolUtils.h>
#include <Memory.h>
#include <SegLoad.h>
#include <Files.h>
#include <OSUtils.h>
#include <OSEvents.h>
#include <DiskInit.h>
#include <Packages.h>
#include <Traps.h>
#include <QDOffscreen.h>
#include <Palettes.h>
#include <LowMem.h>
#endif

void
ramp(int c, int i0, int i1, int n, int k)
{
   int x, r, g, b;
   for (x = 0; x < n; x++) {
      double alpha = x / (double) n;
      r = (int) (the_cmaps[c][i0][0] * (1 - alpha) +
	   the_cmaps[c][i1][0] * alpha);
      g = (int) (the_cmaps[c][i0][1] * (1 - alpha) +
	   the_cmaps[c][i1][1] * alpha);
      b = (int) (the_cmaps[c][i0][2] * (1 - alpha) +
	   the_cmaps[c][i1][2] * alpha);
      SET_TARGET_PALETTE(k + x, r, g, b);
   }
}

int
round_up8(int n)
{
   if (n < 0)
      n = (n - 7) >> 3;
   else
      n = (n + 7) >> 3;
   return n;
}

int
round_up5(int n)
{
   if (n < 0)
      n = (n - 31) >> 5;
   else
      n = (n + 31) >> 5;
   return n;
}

void
step_cmap()
{
   int i;
#if sdl_bomb
   static double last = 0;
   double now = sdl_now(), share = fade_share(now - last);
   last = now;
   for (i = 0; i < 3 * 256; i++)
      current_cmap[i] += fade_part(target_cmap[i / 3][i % 3] - current_cmap[i],
				   share);
#else
   for (i = 0; i < 256; i++) {
      current_cmap[3*i]   += round_up8(target_cmap[i][0] - current_cmap[3*i]);
      current_cmap[3*i+1] += round_up8(target_cmap[i][1] - current_cmap[3*i+1]);
      current_cmap[3*i+2] += round_up8(target_cmap[i][2] - current_cmap[3*i+2]);
   }
#endif
#define difff(x,y) ((x)!=(y))
   for (i = 0; i < 256; i++) {
      if (difff(current_cmap[3*i+0], target_cmap[i][0]) ||
	  difff(current_cmap[3*i+1], target_cmap[i][1]) ||
	  difff(current_cmap[3*i+2], target_cmap[i][2])) {
	 image8_set_cmap(0, 256, current_cmap);
	 return;
      }
   }
}

void brighten_cmap() {
   int i;
   for (i = 0; i < 256; i++) {
      int r = (255 + 4*current_cmap[3*i+0])/5;
      int g = (255 + 4*current_cmap[3*i+1])/5;
      int b = (255 + 4*current_cmap[3*i+2])/5;
      SET_TARGET_PALETTE(i, r, g, b);
   }
}

void pulse_cmap_rotate() {
   int i;
   for (i = 1; i < 220; i++) {
      current_cmap[3*i+0] = current_cmap[(3*i+0+90)%(3*256)];
      current_cmap[3*i+1] = current_cmap[(3*i+0+91)%(3*256)];
      current_cmap[3*i+2] = current_cmap[(3*i+0+92)%(3*256)];
   }
}

/* a gentler pulse_cmap_white: the same band of colours, tinted toward
   white by strength (0..1), with soft edges */
void pulse_cmap_soft(double strength) {
   int i, c;
   if (strength > 1) strength = 1;
   for (i = 1; i < 30; i++) {
      double edge = i < 10 ? i / 10.0 : i < 20 ? 1.0 : (30 - i) / 10.0;
      double a = strength * edge;
      for (c = 0; c < 3; c++)
	 current_cmap[3*i+c] = (int) (current_cmap[3*i+c] * (1 - a) + 255 * a);
   }
}

/* a new palette, faded in (iris uses this on its scene changes).  while a
   view runs hidden, underneath the one on screen, it is that view's own
   palette (hidden_cmap) that changes, not the screen's */
void fade2cmap(cmap_t *p);

/* the performer faded to black (B): bomb's own new palettes, flashes and
   tint wait until colours are asked for, or auto mode is back */
int bomb_black(void) {
   return cmap.cmap == cmap_black && !auto_mode;
}

/* how white a palette place is once a pulse has faded, 0..255 */
int bomb_cmap_rest(int i) {
   const u_char *c = target_cmap[i];
   int low = c[0] < c[1] ? c[0] : c[1];
   return c[2] < low ? c[2] : low;
}

static cmap_t *hidden_cmap = 0;

/* the garden's hits: palette places 1 to 29 go white, by strength, unless
   the garden runs hidden or the performer faded to black */
void pulse_cmap_white();
void bomb_white_pulse(double strength) {
   if (hidden_cmap || bomb_black()) return;
   if (strength > 0.95) pulse_cmap_white();
   else pulse_cmap_soft(strength);
}

void bomb_new_palette(void) {
   if (hidden_cmap) {
      distrib(distrib_new, 0, hidden_cmap, 0);
      return;
   }
   if (bomb_black()) return;
   distrib(distrib_new, 0, &cmap, 0);
   fade2cmap(&cmap);
}

void pulse_cmap_black() {
   int i;
   for (i = 100; i < 150; i++) {
      current_cmap[3*i+0] = current_cmap[3*i+0] * (150 - i) / 50;
      current_cmap[3*i+1] = current_cmap[3*i+1] * (150 - i) / 50;
      current_cmap[3*i+2] = current_cmap[3*i+2] * (150 - i) / 50;
   }
   for (i = 150; i < 250; i++) {
      current_cmap[3*i+0] = 0;
      current_cmap[3*i+1] = 0;
      current_cmap[3*i+2] = 0;
   }
}

void pulse_cmap_white() {
   int i;
   for (i = 1; i < 10; i++) {
      current_cmap[3*i+0] = ((current_cmap[3*i+0] * (10 - i) / 10) +
			     (255 * i / 10));
      current_cmap[3*i+1] = ((current_cmap[3*i+1] * (10 - i) / 10) +
			     (255 * i / 10));
      current_cmap[3*i+2] = ((current_cmap[3*i+2] * (10 - i) / 10) +
			     (255 * i / 10));
   }
   for (i = 10; i < 20; i++) {
      current_cmap[3*i+0] = 255;
      current_cmap[3*i+1] = 255;
      current_cmap[3*i+2] = 255;
   }
   for (i = 20; i < 30; i++) {
      current_cmap[3*i+0] = ((current_cmap[3*i+0] * (i - 20) / 10) +
			     (255 * (30 - i) / 10));
      current_cmap[3*i+1] = ((current_cmap[3*i+1] * (i - 20) / 10) +
			     (255 * (30 - i) / 10));
      current_cmap[3*i+2] = ((current_cmap[3*i+2] * (i - 20) / 10) +
			     (255 * (30 - i) / 10));
   }
}

void
fade2cmap(cmap_t *p)
{
   int r, g, b, x;
   int c, i, i0, i1, i2;

   switch (p->cmap) {
    case cmap_mono:
      for(x=0;x<256;x++) {
	 SET_TARGET_PALETTE(x,x,x,x);
      }
      break;
    case cmap_mono4:
      i0 = p->index;
      i1 = p->index2;
      for(x=0;x<256;x++) {
	 if (x == i0) {
	    r = (i1&3)<<4;
	    g = (i1&12)<<2;
	    b = (i1&48);
	 } else
	    r = g = b = (x&63)<<2;
	 SET_TARGET_PALETTE(x,r,g,b);
      }
      break;
    case cmap_loop:
      c = p->index;
      i0 = R%256;
      i1 = next_contrasting_color(c, i0, 60000);
      i2 = next_contrasting_color(c, i1, 60000);
      ramp(c, i0, i1, 64, 0);
      ramp(c, i1, i2, 64, 64);
      ramp(c, i2, i1, 64, 128);
      ramp(c, i1, i0, 64, 192);
      break;
    case cmap_path:
      if (1) {
	 int n = 10;
	 int len = 30000;
	 int each = 256/(n+1);
	 c = p->index;
	 i2 = i0 = R%256;
	 for (i = 0; i < n; i++) {
	    i1 = next_contrasting_color(c, i0, len);
	    ramp(c, i0, i1, each, i*each);
	    i0 = i1;
	 }
	 ramp(c, i1, i2, 256 - n*each, n*each);
      }
      break;
    case cmap_heat:
      /* black -> midred -> red -> yellow -> white
	 -> = 64 */
      for (x = 0; x < 128; x++) {
	 r = g = 255;
	 b = x << 1;
	 SET_TARGET_PALETTE(128 + x, r, g, b);
      }
      for (x = 0; x < 64 ;x++) {
	 r = 255;
	 b = 0;
	 g = x<<2;
	 SET_TARGET_PALETTE(64 + x, r, g, b);
      }
      for(x = 0; x < 64; x++) {
	 r = x<<2;
	 g = 0;
	 b = 0;
	 SET_TARGET_PALETTE(x, r, g, b);
      }
      break;
    case cmap_plain:
      i = p->index;
      for (x = 0; x < 256; x++) {
	 r = the_cmaps[i][x][0];
	 g = the_cmaps[i][x][1];
	 b = the_cmaps[i][x][2];
	 SET_TARGET_PALETTE(x,r,g,b);
      }
      break;
    case cmap_split:
      i = p->index;
      for(x=0;x<128;x++) {
	 r = the_cmaps[i][x][0];
	 g = the_cmaps[i][x][1];
	 b = the_cmaps[i][x][2];
	 SET_TARGET_PALETTE(x,r,g,b);
      }
      i = p->index2;
      for(x=128;x<256;x++) {
	 r = the_cmaps[i][x][0];
	 g = the_cmaps[i][x][1];
	 b = the_cmaps[i][x][2];
	 SET_TARGET_PALETTE(x,r,g,b);
      }
      break;
    case cmap_noise:
      for (x = 0; x < 256; x++) {
	 SET_TARGET_PALETTE(x,R,R,R);
      }
      break;
    case cmap_black:
      for (x = 0; x < 256; x++) {
	 SET_TARGET_PALETTE(x,0,0,0);
      }
      break;
   case cmap_ramp:
     c = p->index;
     i0 = R%256;
     i1 = next_contrasting_color(c, i0, 80000);
     ramp(c, i0, i1, 256, 0);
     break;
   }
}

void set_remap(int mask, int rm) {
	int x;
    for (x = 0; x <= mask && x < max_heat; x++) {
	     int r;
	     r = (rm && mask)    /* mask 0: avoid 0/0 */
			 ? (int)(255 * x / (double)mask)
			 : x;
		 r = r & 255;
	     if (0 == r) r = 1;
	     if (255 == r) r = 254;
		 remap[x] = r;
    }
}


/* spook */
int
count_bits16(int i)
{
   int b, r = 0;
   for (b = 1; b < 0x10000; b = b << 1)
      if (b & i)
	 r++;
   return r;
}

/* find last set, like ffs */
int
fls(int i)
{
   int r = 1;
   int b = 1;
   while (b < i) {
      r++;
      b = b << 1;
   }
   return r;
}

void
init_masks()
{
   int i, c;
   c = 0;
   i = 1;
   while (c < max_heat) {
      if (8 < count_bits16(i)) {
	 masks[c++] = i;
      }
      i += 2;
   }
}

int
compare_integers(const void *k, const void *a)
{
   return *(int *)a - *(int *)k;
}

/* generally should just keep the index */
int
next_mask(int mask, int d)
{
   int s = (d > 0) ? 2 : -2;
   d = abs(d);
   d = (d > 0) ? d : -d;
   while (d) {
      if (8 < count_bits16(mask))
	 d--;
      mask += s;
   }
   return mask;
#if 0
   r = bsearch(&mask, masks, max_heat, sizeof(int), compare_integers);
   if (NULL == r)
      return masks[0];
   i = (r - masks + d) % max_heat;
   return masks[i];
#endif
}

int load_title(char *fn)
{
   int i;
   Image im;
#if !use_sioux
   /* set cmaps to grayscale */
   for (i = 0; i < 256; i++) {
      int *v = &current_cmap[3*i];
      v[0] = v[1] = v[2] = i;
   }
   image8_set_cmap(0, 256, current_cmap);

   image_init(&im);
   if (TCL_ERROR == image_read(&im, fn))
      return 0;
   image8_blit(&im, &fb);
   image8_flush();
#endif
   return 1;
}

#if mac_bomb

int GetBit( const void *data, int offset )
{
   int d = ((unsigned char *)data)[offset >> 3];
   return (d & (1 << (offset & 7))) != 0;
}

#endif


int
bomb_getkey() {
#if win_bomb
	extern int win_getkey();
	return win_getkey();
#endif
#if sdl_bomb
	return sdl_getkey();
#endif
#if vga_bomb && xws_bomb
   if (!running_x)
#endif
#if vga_bomb
   return vga_getkey();
#endif
#if (xws_bomb|ogl_bomb)
   {
     XEvent ev;
	 /*keep an eye an the key presses of all interesting windows*/
     if (XCheckMaskEvent(disp, KeyPressMask, &ev)) {
       KeySym s;
       s = XKeycodeToKeysym(disp, ev.xkey.keycode, 0);
       /* doesn't work for shifted digits */
       if (s > 255) return 0;
       if (ShiftMask&ev.xkey.state) {
	 int r = ((int)s) - ('a' - 'A');
	 if (r < 32) r += 48;
	 return r;
       }
       if (ControlMask&ev.xkey.state) {
	 return ((int)s) - 'a' + 1;
       }
       return (int) s;
     } else
       return 0;
   }
#endif
#if mac_bomb
#if use_sioux
#  define GetMacEvent GetNextEvent
#else
#  define GetMacEvent GetOSEvent
#endif
   static EventRecord gEvent;
   if (GetMacEvent( keyDownMask, &gEvent)) {
      int key = gEvent.message & charCodeMask;
      if ('q' == key && (gEvent.modifiers & cmdKey))
         return 3;
      else
         return(key);
   } else
      return(0);
#endif
}

void bomb_exit() {
  if (recording)
    fclose(recording);

  exit_sound();
#if mac_bomb
  if (1) {
    GrafPtr wPort;
    FlushEvents(everyEvent - osMask - diskMask, 0);
  }
  ExitToShell();
#endif
#if vga_bomb
#if xws_bomb
  if (!running_x)
#endif
  vga_setmode(TEXT);
#endif
#if win_bomb
  bomb_exit_flag = 1;
#else
  printf("\nbye\n");
  exit(0);
#endif
}

#if ogl_bomb || vga_bomb || xws_bomb || sdl_bomb
void init_random() {
   int t = time(NULL);
#if sdl_bomb
   chance_seed(argd("seed", t));
#else
   srandom(argd("seed", t));
#endif
}
#endif

#if mac_bomb
void
init_random()
{
   srand(argd("seed", TickCount()));
}

void
init_mac()
{

#if mac_bomb
   if (1) {
      Ptr base_address;
      SysEnvRec This_mac;
      Rect *rr;
      int cx, cy;
      CWindowPtr myWindow;

      printf("init bomb\n");
#if !use_sioux
      InitGraf(&qd.thePort);
      InitFonts();
      FlushEvents(everyEvent - osMask - diskMask, 0);
      InitWindows();
      InitCursor();
      MaxApplZone();
      MoreMasters();
      HideCursor();
#endif
      SysEnvirons( 1, &This_mac );
      if ( This_mac.hasColorQD ) {
         GDHandle the_monitor;
         the_monitor = GetMainDevice();         /* Get monitor with the menuBar on it. */
         if ((**(**the_monitor).gdPMap).pixelSize != 8)
            SetDepth(the_monitor, 8, 0, 0);	/* Make sure we have 8-bit pixels */
         base_address = (**(**the_monitor).gdPMap).baseAddr;
         fb.stride = ((**(**the_monitor).gdPMap).rowBytes & 0x3FFF);
         rr = &(**(**the_monitor).gdPMap).bounds;
         SetGDevice(the_monitor);
       //  world_x = (**the_monitor).gdRect.left;
       //  world_y = (**the_monitor).gdRect.top;
      } else {
	 ExitToShell();   /* Not much point if we don't have color quickdraw. */
   }
   
#if !use_sioux
   if (1) {
      int i, j;
     /* open window covering entire screen so things will be redrawn when the app quits */
      myWindow = (CWindowPtr) NewCWindow(0, rr, "\pBomb", 1, 0, (WindowPtr) -1, 0, 0);
      SetPort((WindowPtr)myWindow);
      for (i = rr->top; i < rr->bottom; i++)
         for (j = rr->left; j < rr->right; j++)
            *(((u_char*)base_address) + j + (i * fb.stride)) = 0;
   }
#endif

#if d_pix_rep
/*if usersettable
else
*/
pix_rep = d_pix_rep;
#ifdef copy_bits
      if (1) {
      extern PixMapPtr  offscreenPixMapP, windowPixMapP;
      extern Rect       windowRect, offscreenRect;
      PixMapHandle	offscreenPixMapH, windowPixMapH;
      GWorldPtr         offscreenWorldP;
      GWorldPtr         saveWorld;
      GDHandle      	saveDevice;
   
      SetRect(&windowRect, 0, 0, pix_rep*320, pix_rep*200);
      SetRect(&offscreenRect, 0, 0, 320, 200);
      OffsetRect(&windowRect, (rr->right - rr->left - (pix_rep*320)) / 2 & (~3), (rr->bottom - rr->top - (pix_rep*200)) / 2);
   // Get the Graphics World and Device associated with the window
      GetGWorld(&saveWorld, &saveDevice);
   // Set a pointer to the windows PixMap
      windowPixMapH = GetGWorldPixMap(saveWorld);
      HLockHi((Handle)windowPixMapH);
      LockPixels(windowPixMapH);
      windowPixMapP = *windowPixMapH;

   // Set Up Offscreen GWorld
      if (NewGWorld(&offscreenWorldP, 0, &offscreenRect, 0, saveDevice, noNewDevice))
         DebugStr("\pCan't get GWorld.");
   // Set a pointer to the Offscreen World's PixMap
      offscreenPixMapH = GetGWorldPixMap(offscreenWorldP);
      HLockHi((Handle)offscreenPixMapH);
      LockPixels(offscreenPixMapH);
      offscreenPixMapP = *offscreenPixMapH;
   // Set up fb.
      fb.p = (Byte*) (*offscreenPixMapH)->baseAddr;
      fb.stride = (*offscreenPixMapH)->rowBytes & 0x3fff;
   }
#else
   if (1) {
      extern unsigned char *real_screen_base;
      extern int real_screen_stride;
      cy = (rr->bottom - rr->top - (pix_rep*200)) / 2;
      cx = (rr->right - rr->left - (pix_rep*320)) / 2;
      real_screen_base = ((u_char *) base_address) + (cy * fb.stride) + cx;
      real_screen_stride = fb.stride;
      fb.p = malloc(320 * 200);
      fb.stride = 320;
   }
#endif
#else
   cy = (rr->bottom - rr->top - 200) / 2;
   cx = (rr->right - rr->left - 320) / 2;
   fb.p = ((u_char *) base_address) + (cy * fb.stride) + cx;
#endif
   fb.width = 320;
   fb.height = 200;
   }
#endif
}
#endif

char *svga_buffer_base;

#if vga_bomb
void
init_vga()
{
   vga_modeinfo *modeinfo;
   vga_init();
   vga_setmode(G320x200x256);
   // modeinfo = vga_getmodeinfo(G320x200x256);
   svga_buffer_base = vga_getgraphmem();
   fb.p = malloc(320 * 200); // vga_getgraphmem();
   fb.stride = 320;
   fb.width = 320;
   fb.height = 200;

}
#endif

#if ogl_bomb || xws_bomb

int
screen_number (Screen *screen)
{
  Display *dpy = DisplayOfScreen (screen);
  int i;
  for (i = 0; i < ScreenCount (dpy); i++)
    if (ScreenOfDisplay (dpy, i) == screen)
      return i;
  abort ();
}


int
visual_class (Screen *screen, Visual *visual)
{
  Display *dpy = DisplayOfScreen (screen);
  XVisualInfo vi_in, *vi_out;
  int out_count, c;
  vi_in.screen = screen_number (screen);
  vi_in.visualid = XVisualIDFromVisual (visual);
  vi_out = XGetVisualInfo (dpy, VisualScreenMask|VisualIDMask,
			   &vi_in, &out_count);
  if (! vi_out) abort ();
  c = vi_out [0].class;
  XFree ((char *) vi_out);
  return c;
}


int
visual_depth (Screen *screen, Visual *visual)
{
  Display *dpy = DisplayOfScreen (screen);
  XVisualInfo vi_in, *vi_out;
  int out_count, d;
  vi_in.screen = screen_number (screen);
  vi_in.visualid = XVisualIDFromVisual (visual);
  vi_out = XGetVisualInfo (dpy, VisualScreenMask|VisualIDMask,
			   &vi_in, &out_count);
  if (! vi_out) abort ();
  d = vi_out [0].depth;
  XFree ((char *) vi_out);
  return d;
}


init_x()
{
  Screen *scrn;
  XSetWindowAttributes attr;
  XWindowAttributes xgwa;
  XGCValues argh;
  int fb_sz;
  unsigned long valuemask;
/*caolan begin*/
  int tempwidth,tempheight;
  int stat;
  Window parent, *children, *child2, winret;
  unsigned int nchildren,i;

/*caolan end*/


  disp = XOpenDisplay(NULL);
  if (NULL == disp) {
    fprintf(stderr, "couldn't open display.\n");
    exit(1);
  }
  scrn = DefaultScreenOfDisplay(disp);
#if ogl_bomb
  if (1) {
    int attrs[] = {None};
    vl = glXChooseVisual(disp, 0, attrs);
    if (NULL == vl) {
      fprintf(stderr, "couldn't find GLX visual.\n");
      exit(1);
    }
  }
#endif
  visual = DefaultVisualOfScreen (scrn);
  attr.event_mask = KeyPressMask;
  valuemask = CWEventMask;
  if (PseudoColor == visual_class(scrn, visual)) {
    xws_cmap = XCreateColormap(disp, RootWindowOfScreen(scrn),
			       visual, AllocAll);
    valuemask |= CWColormap;
    attr.colormap = xws_cmap;
  }


/*	begin caolan */
if ((multiply == 0) && (!do_tile))
	{
	  /* commented out code makes the pixel replication "round up"
	     resulting in truncated input.  i prefer to round down and have
	     a black border -spot */

	tempwidth = (WidthOfScreen(scrn))/320;
	/* if ((tempwidth * 320) <  (WidthOfScreen(scrn))) tempwidth++; */
	tempheight = (HeightOfScreen(scrn))/200;
	/* if ((tempheight * 200) <  (HeightOfScreen(scrn))) tempheight++; */

	/* if (tempwidth > tempheight) pix_rep = tempwidth;
	else pix_rep = tempheight; */

	if (tempwidth > tempheight) pix_rep = tempheight;
	else pix_rep = tempwidth;
	}
else if (multiply > 0)
	pix_rep = multiply;


if ((do_tile) && (notiles == 0))
	{
	tempwidth = (WidthOfScreen(scrn))/(320*pix_rep);
	if ((tempwidth * (320*pix_rep)) <  (WidthOfScreen(scrn)))
		tempwidth++;
	tempheight = (HeightOfScreen(scrn))/(200*pix_rep);
	if ((tempheight * (200*pix_rep)) <  (HeightOfScreen(scrn)))
		tempheight++;

	if (tempwidth > tempheight)
		notiles = tempwidth;
	else 
		notiles = tempheight;
	}
else if (!do_tile)
	notiles=1;
  
/* use root window or not, use default magnification or user defined value */
/* determine offset into offscreen representation to show at 0,0 */
 if (use_windowid) {
   win = windowid;
   dest_x = 0;
   dest_y = 0;
 } else
if (!use_root)
	{
	win = XCreateWindow(disp,
				RootWindowOfScreen(scrn),
				(WidthOfScreen(scrn)-pix_rep*320)/2,
				(HeightOfScreen(scrn)-pix_rep*200)/2,
				pix_rep*320, pix_rep*200, 5, CopyFromParent,
				InputOutput, visual, valuemask, &attr);
	XMapWindow(disp, win);
	/*get keystrokes from this main window */
	XSelectInput(disp, win, KeyPressMask);

	dest_x=0;
	dest_y=0;
  	}
else
	{
	  win = RootWindowOfScreen(scrn);

	/*the default is to find a pix_rep that will fully cover the screen*/

if (!do_tile)
	{
	dest_x = (WidthOfScreen(scrn)-pix_rep*320)/2;
	dest_y = (HeightOfScreen(scrn)-pix_rep*200)/2;
	}
else
	{
	dest_x = (WidthOfScreen(scrn)-pix_rep*notiles*320)/2;
	dest_y = (HeightOfScreen(scrn)-pix_rep*notiles*200)/2;
	}

	if (((pix_rep*notiles*320) >= (WidthOfScreen(scrn))) &&
		((pix_rep*notiles*200) >= (HeightOfScreen(scrn))) )
		fullscreen=1;

	/*get keystrokes from this main window */
	XSelectInput(disp, win, KeyPressMask);
	/*but this is different for RootWindows, lets try and see if we can get
	the real input that the user might try and input into the RootWindow*/
	stat = XQueryTree(disp, win, &winret, &parent, &children, &nchildren);
	for(i=0; i < nchildren; i++)
		XSelectInput(disp, children[i], KeyPressMask);

	/*XSetWindowBackground(disp,win,BlackPixelOfScreen(scrn));*/

    attr.backing_store=0;
    valuemask = CWBackingStore;
	XChangeWindowAttributes(disp,win,valuemask,&attr);
  	}

	XGetWindowAttributes(disp,win,&xgwa);
	/* printf("bit_gravity is %d\nwin_gravity is %d\nclass is %d\n,backing_store is %d\nbacking_planes is %d\n,backing_pixel is %d\nsave_under is %d\n",xgwa.bit_gravity,xgwa.win_gravity,xgwa.class,xgwa.backing_store,xgwa.backing_planes,xgwa.backing_pixel,xgwa.save_under); */
	
/* end caolan */

  depth = visual_depth(DefaultScreenOfDisplay(disp), visual);

#if xws_bomb
  argh.function = GXcopy;
  gc = XCreateGC(disp, win, GCFunction, &argh);
  fb_bpp = ((8 == depth) ? 1 : (16 == depth) ? 2 : 4);
#else
  fb_bpp = 1;
#endif
  fb_sz = 320 * 200 * fb_bpp;
  fb.p = malloc(fb_sz);
  fb.stride = 320;
  fb.width = 320;
  fb.height = 200;

#if xws_bomb
  {
    if (1 == pix_rep && fb_bpp == 1)
      image_buf = (char *) fb.p;
    else
      image_buf = malloc(320 * 200 * pix_rep * pix_rep * fb_bpp);
#ifdef HAVE_XSHM_EXTENSION
	xws_image = create_xshm_image(disp, visual, depth, ZPixmap, 0, &shm_info, 
		pix_rep*320, pix_rep*200);
	if (xws_image)
		{
		free(image_buf);
		image_buf = xws_image->data;
		}
	else
		{
		use_shm=0;
		fprintf(stderr,"XSHM extension not working, using slower method\n");
		}
#endif /* HAVE_XSHM_EXTENSION */

	 if (xws_image == NULL) 
		xws_image = XCreateImage(disp, visual, depth, ZPixmap, 0, image_buf, 
			pix_rep*320, pix_rep*200, 8, 0);
  }
#endif
#if ogl_bomb
  if (1) {
    GLXContext cx;
    cx = glXCreateContext(disp, vl, 0, GL_TRUE);
    glXMakeCurrent(disp, win, cx);
    glRasterPos2f(-1.0, -1.0);
    glPixelZoom(pix_rep, pix_rep);
  }
#endif
  delay = 3.5;
}
#endif

void
init_rule_mask(char *s)
{
  int n, i, mask, adding, first;

  rule_mask = -1;

  if (s) {

    n = strlen(s);
    i = 0;
    first = 1;
    while (i < n) {
      if (s[i] == '-') {
	adding = 0;
	i++;
      } else if (s[i] == '+') {
	adding = 1;
	i++;
      } else
	adding = 1;

      if (!*s) goto fail;

      if (!strncmp(s+i, "acidlife", 8)) {
	mask = (1 << rule_acidlife2)|(1 << rule_acidlife1);
	i += 8;
      } else if (!strncmp(s+i, "anneal", 6)) {
	mask = (1 << rule_rug_anneal) | (1 << rule_rug_anneal2);
	i += 6;
      } else if (!strncmp(s+i, "rugrug", 6)) {
	mask = (1 << rule_rug_rug);
	i += 6;
      } else if (!strncmp(s+i, "static", 6)) {
	mask =  (1 << rule_static);
	i += 6;
      } else if (!strncmp(s+i, "flame", 5)) {
	mask =  (1 << rule_rotorug);
	i += 5;
      } else if (!strncmp(s+i, "brain", 5)) {
	mask =  (1 << rule_rug_brain);
	i += 5;
      } else if (!strncmp(s+i, "image", 5)) {
	mask =  (1 << rule_rug_image);
	i += 5;
      } else if (!strncmp(s+i, "shade", 5)) {
	mask =  (1 << rule_shade);
	i += 5;
      } else if (!strncmp(s+i, "quad", 4)) {
	mask =  (1 << rule_quad);
	i += 4;
      } else if (!strncmp(s+i, "fuse", 4)) {
	mask =  (1 << rule_fuse);
	i += 4;
      } else if (!strncmp(s+i, "wave", 4)) {
	mask =  (1 << rule_wave);
	i += 4;
      } else if (!strncmp(s+i, "fuse", 4)) {
	mask = 3 | (1 << rule_fuse);
	i += 4;
      } else if (!strncmp(s+i, "slip", 4)) {
	mask = (1 << rule_slip);
	i += 4;
      } else if (!strncmp(s+i, "rug", 3)) {
	mask = 3 | (1 << rule_rug3);
	i += 3;
      } else if (!strncmp(s+i, "rd", 2)) {
	mask =  (1 << rule_rd2) | (1 << rule_rd);
	i += 2;
      } else
	goto fail;

      // printf("%d %x\n", adding, mask);

      if (adding) {
	if (first) {
	  rule_mask = mask;
	  first = 0;
	} else
	  rule_mask |= mask;
      } else
	rule_mask &= ~mask;
    }
  }
  // printf("mask=%x\n", rule_mask);
  return;

fail:
  printf("malformed rule mask: %s\n", s);
  rule_mask = -1;
}

void
bomb_init()
{
   int i;

#if !win_bomb
   printf("bomb v%s\n", VERSION);
#endif

   init_random();

#if vga_bomb && xws_bomb
   if (getenv("DISPLAY")) {
     running_x = 1;
     init_x();
   } else {
     running_x = 0;
     init_vga();
   }
#else
#if vga_bomb
   init_vga();
#endif
#if ogl_bomb|xws_bomb
   init_x();
#endif
#if sdl_bomb
   sdl_init();
#endif
#endif

   stabilize_fps = 1; // (int) getenv("fps");
   fps = 10.0; // just a guess

   gparam = &rule.speed;

   init_sound();

   for (i = 0; i < status_string_length; i++)
	   status_string[i] = ' ';

#ifndef win_saver
   if (!use_guile) {
      char s[1000];
      int i = 0;
      sprintf(s, "%stitle.gif", DATA_DIR);
      load_title(s);
   }
#endif
    init_masks();
    init_rotor();
    init_images();
    init_seq();
    init_cmaps();

#if use_mpeg
    mpeg_init();
#endif

   distrib(distrib_new, &rule, &cmap, &fill2);
   rule.drift_time = 0.0;
   drive_with_image(current_image);

#ifndef win_saver
   /* start out with basically the same rule */
   rule.rule = rule_rug;
   rule.speed = -1;
   rule.speed_base = -1;
   rule.mask = 255;
   rule.remap = 0;
   rule.randomized_underflow = 1;
   rule.speed_beat_size = sound_present ? 7 : 0;
   cmap.cmap = cmap_plain;
   cmap.index = R%ncmaps;

   if (randomstart | (!((1 << rule.rule) & rule_mask))) {
     distrib(distrib_new, &rule, 0, &fill2);
     fill_board(&fill2);
   } else
     pix2heat(&fb, &board[dbuf]);

   fade2cmap(&cmap);
#else
   fade2cmap(&cmap);
   image8_set_cmap(0, 256, target_cmap);
   fill_board(&fill2);
#endif


   set_remap(rule.mask, rule.remap);
   delayed_fill = 0;

   /* this forces the next several rule changes */
#if !sdl_bomb
   auto_rule = 4;            /* the same four views first, every time */
#endif

   // while (0 == bomb_getkey());

   begin_timer();

}

int
rule_symmetry(int rule)
{
   int r;
   switch (rule) {
    case rule_rd: r = sym_tile4_stack2; break;
    case rule_wave:
    case rule_rug_brain:
    case rule_rug_anneal: 
    case rule_rug_anneal2: r = sym_tile4; break;
    case rule_acidlife2: r = sym_mirror4; break;
    case rule_acidlife1: r = sym_mirror2; break;
    case rule_fuse:
    case rule_iris:
    case rule_garden:
    case rule_ribbons:
    case rule_slip: r = sym_frame_buffer; break;
    case rule_static: /* false, but useful */
    default:
      r = sym_one; break;
   }
   return r;      
}

void
change_rules(int old, int new, image8_t *fb)
{
   int old_sym = rule_symmetry(old);
   int new_sym = rule_symmetry(new);

   if (new == rule_rug_image && old != new) {
      drive_with_image(current_image);
   }
   if (old_sym == new_sym)
      return;
   if (sym_frame_buffer == old_sym) {
      pix2heat(fb, &board[dbuf]);
      old_sym = sym_one;
   }
   change_rules2(old_sym, new_sym, &board[dbuf]);
   change_rules2(old_sym, new_sym, &board2[dbuf]);
   /* some of the rules don't copy board2
      rug_rug is always going to fail sometimes until
      dbuf/frame&1 is resolved XXX */
   change_rules2(old_sym, new_sym, &board2[1-dbuf]);
}

static last_rec_event = 0;

void
record1(char *s, int *n, int nv)
{
  if (*n == nv) return;

  if (recording &&
      frame != last_rec_event) {
    fprintf(recording, "(frame %d)\n", frame - last_rec_event);
    last_rec_event = frame;
  }
  *n = nv;
  if (recording) {
    fprintf(recording, "(%s %d)\n", s, nv);
  }
}

static int breed_rnd(void) { return R & 0x7fffffff; }

void
distrib(int dist, rule_t *rulep, cmap_t *cmap, fill_t *fill)
{
   int x, b, i, nbits, nv;
#if sdl_bomb
   if (rulep == &rule && (dist & distrib_new)) look_bred = 0;
#endif
   if (rulep) {
      static int distrib[] =
      {rule_rug, rule_rd, rule_rug_brain, rule_rotorug, rule_rug_image};
      if (!(distrib_continuous & dist)) {
	 init_rotate();
	 init_shade();
	 init_wave();
	 if (!(distrib_rule_lock & dist)) {
	   do {
	     if (auto_rule) {
	       nv = distrib[auto_rule%alen(distrib)];
	       auto_rule--;
	     } else {
	       static pace_recent_t recent;
	       int fav = 1 << rule_garden;
	       for (i = 0; i < alen(distrib); i++) fav |= 1 << distrib[i];
	       nv = pace_pick_view(rulep == &rule ? &recent : 0, rulep->rule,
				   nrules, rule_mask, fav, breed_rnd);
	       break;
	     }
	   } while (0 == (rule_mask & (1 << nv)));
	   record1("rule", &rulep->rule, nv);
	 }
	 record1("cycle-bkg", &rulep->cycle_bkg, (0 == R%10));
	 record1("brain", &rulep->brain, R);
	 if (high_growth_game(rulep)) {
	    delayed_fill = 1;
	 }
	 if (rule_rug_brain == rulep->rule)
	    record1("brain-shift", &rulep->brain_shift, (R%4) ? 0 : ((R%3) ? (R%5) : (R%25)));
	 else
	    record1("brain-shift", &rulep->brain_shift, R);
	 random_control_point(&rulep->flame_cp);
	 for (i = 0; i < flame_nspan; i++)
	   random_control_point(rulep->flame_span+i);
	 if (auto_rule) {
	    int i, j;
	    static int best[] = {0, 1, 2, 5};
	    int v = best[R%alen(best)];
	    for (i = 0; i < NXFORMS; i++) {
	       for (j = 0; j < NVARS; j++)
		  rulep->flame_cp.xform[i].var[j] = 0.0;
	       rulep->flame_cp.xform[i].var[v] = 1.0;
	    }	    
	 }
	 pick_liss_coefs();

	 if (auto_rule) {
	    record1("drift", &rulep->drift, 4);
	 } else if (rule_fuse == rulep->rule)
	    record1("drift", &rulep->drift, (R%5) ? (R%2) : ((R%2)+2));
	 else
	    record1("drift", &rulep->drift, R);
	 rulep->image_window_size = 2 + R%5;
	 rulep->speed_beat_speed = (R%3) ? (5 + R%10) : (30 + R%30);
	 if ((sound_present && (R%3)) || 0 == (R%3))
		rulep->speed_beat_size = (R%2) ? (4 + R%12) : (10 + R%22);
	 else
		rulep->speed_beat_size = 0;
	 rulep->seq[0] = R;
	 seq_start(rulep->seq);
	 p1 = R;
	 current_image = R;
      }
      rulep->fastflip_rate = ((R&1) ? 0 :
			      ((R&1) ? (R%5) :
			       (5+(R%20))));
      if (1) {
         int rbase = 4 + R%8;
         for (i = 0; i < MAXRHYTHM; i++)
	    rulep->rhythm[i] = (R%3 + 1)*rbase;
      }
      rulep->bsize = (R%4) ? (20 + R%20 + R%20) : (60 + R%80);
      rulep->randomized_underflow = R&1;
      rulep->search_time = 2 + R%5;
      if (R%2) {
	 rulep->hot = 200;
	 rulep->cool = 5 + R%20 + R%20;
      } else {
	 rulep->hot = 1 + 5 * (R%3);
	 rulep->cool = 5 + R%20 + R%10 + rulep->hot;
      }
      if ((distrib_original & dist) ||
	  rule_acidlife1 == rulep->rule ||
	  rule_acidlife2 == rulep->rule ||
	  rule_rotorug == rulep->rule) {
	 nbits = R%7 + 8;
	 rulep->mask = (1<<nbits) - 1;
	 for (b = R%4; b; b--)
	    rulep->mask &= ~(2<<(R%nbits));
      } else {
	 nbits = 8 + (R%3 + 1) * (R%2 + 1);
	 rulep->mask = (1<<nbits) - 1;
	 for (b = R%3 + 1; b; b--)
	    rulep->mask &= ~(2<<(R%nbits));
      }

      switch (rulep->rule) {
       case rule_acidlife1:
	 x = -(1 + (rulep->mask/100) + R%(rulep->mask/30));
	 break;
       case rule_acidlife2:
	 x = -(R%20);
	 break;
       case rule_rotorug:
	 x = -(9 + R%(rulep->mask/30));
	 break;
       case rule_wave:
	 x = -(10 + R%10);
	 break;
       default:
	 if (distrib_original & dist)
	    x = -(9 + R%(rulep->mask/30));
	 else
	    x = -1;
	 break;
      }
      rulep->speed_base = x;
      rulep->speed = x;

      if (R%4)
	 rulep->driver_slowdown = 1 + R%8 + R%7;
      else
	 rulep->driver_slowdown = 13 + R%8;


      rulep->drift_speed = 8 + R%5;
	  rulep->remap = R%4;

	  set_remap(rulep->mask, rulep->remap);
   
   }
   if (cmap) {
     int nc;
      static distrib0[] = {cmap_plain, cmap_plain, cmap_plain,
			   cmap_loop, cmap_path, cmap_path};
      static distrib[] = {cmap_mono, cmap_mono, cmap_mono4, cmap_heat};
      static distrib1[] = {cmap_mono, cmap_ramp, cmap_plain};
      if (rule.rule == rule_fuse) {
	nc = distrib1[R%alen(distrib1)];
      } else if (rule.rule == rule_acidlife1)
	 nc = cmap_split;
      else if ((rule.rule == rule_rd) && (R&1))
	 nc = cmap_path;
      else if ((rule.rule == rule_rd2) ||
	       (rule.rule == rule_quad))
	nc = cmap_plain;
      else if (R%7)
	 nc = distrib0[R%alen(distrib0)];
      else if (R%100)
	 nc = distrib[R%alen(distrib)];
      else
	 nc = cmap_noise;

      record1("color-type", &cmap->cmap, nc);
      record1("color" , &cmap->index,  R%ncmaps);

      cmap->index2 = R%ncmaps;
   }
   if (fill) {
      static distrib[] = {fill_vnoise, fill_noise};
	  if (rule.rule == rule_rd ||
		  rule.rule == rule_rd2 ||
		  R%2)
		fill->fill = distrib[R%alen(distrib)];
	  else
        fill->fill = R%nfills;
   }
}

double adjust_speed(double dt) {
	return dt * 10.0 / fps;
}

void print_state(rule_t *r) {
   printf("rule=%d\n", r->rule);
   printf("speed=%d\n", r->speed);
   printf("mask=%d\n", r->mask);
   printf("randomized_underflow=%d\n", r->randomized_underflow);
   printf("cycle_bkg=%d\n", r->cycle_bkg);
   printf("remap=%d\n", r->remap);
   printf("floor=%d\n", r->floor);
   printf("driver_slowdown=%d\n", r->driver_slowdown);
   printf("brain=%d (%d)\n", r->brain, iclamp(r->brain, 44));
   printf("brain_shift=%d (%d)\n", r->brain_shift, iclamp(r->brain_shift, 26));
   printf("hot=%d\n", r->hot);
   printf("cool=%d\n", r->cool);
   printf("speed_base=%d\n", r->speed_base);
   printf("speed_beast_speed=%d\n", r->speed_beat_speed);
   printf("speed_beat_size=%d\n", r->speed_beat_size);
   printf("drift=%d (%d)\n", r->drift, iclamp(r->drift, 9));
   printf("drift_speed=%d\n", r->drift_speed);
   printf("bsize=%d\n", r->bsize);
   
   printf("p1=%d\n", p1);
   printf("cmap=%d\n", cmap.index);
}
   


flip_image(int rule_lock)
{
   /* Z = zxC-b */ /* at one point, that meant something */
   int im = seq_next_image(rule.seq);
   file_to_image(im, current_image);
   distrib(distrib_new | distrib_continuous | rule_lock, &rule, 0, &fill2);
   fill_board(&fill2);
}

int grad_state;
#if 0

int grad_step(int steps) {
   int res;
   /* fprintf(stderr, "gs%d ", grad_state); */
   if (0 == grad_state)
      return 1;
   else if (grad_none == grad_state) {
      grad_state = steps;
   } else if (1 == grad_state ||
	      9 == ((steps - grad_state)%10)) {
      image2grad(&board2[dbuf], &board3[0], 1);
   } else {
      blur(&board2[dbuf], &board2[1-dbuf]);
   }

   grad_state--;
   res = ((steps - grad_state) > 10)
      || (0 == grad_state);
   fprintf(stderr, " %d ", res);
   return res;
}
#endif


cmap_permute_bits()
{
   int i;
   for (i = 0; i < 256; i++) {
      int j = (i >> 1) | ((i&1) << 7);
      int r = current_cmap[3*j+0];
      int g = current_cmap[3*j+1];
      int b = current_cmap[3*j+2];
      SET_TARGET_PALETTE(i, r, g, b);
   }
}

#define Rz(d,n) if (n <= 0) return; else d = R%(n)
void
image_to_heat(Image *src_img, image8_t *fb, board_t *board)
{
   int bsize = rule.bsize;
   int dest_x, dest_y;
   Image src_rect;
   image8_t dest = *fb;
   int move_heat = 1;

   switch (rule_symmetry(rule.rule)) {
    case sym_tile4:
    case sym_mirror4:
      Rz(dest_x, (fb->width>>1) - bsize);
      Rz(dest_y, (fb->height>>1) - bsize);
      break;
    case sym_mirror2:
      Rz(dest_x, (fb->width>>1) - bsize);
      Rz(dest_y, fb->height - bsize);
      break;
    case sym_frame_buffer:
      move_heat = 0;
    default:
      Rz(dest_x, fb->width - bsize);
      Rz(dest_y, fb->height - bsize);
      break;
   }
   image_random_tile(&src_rect, src_img, bsize);
   dest.p = fb->p + fb->stride * dest_y + dest_x;
   dest.width = src_rect.width;
   dest.height = src_rect.height;
   /* could be any operation here, not just copy */
   if (1) {
      int i, j;
      for (i = 0; i < src_rect.height; i++)
	 for (j = 0; j < src_rect.width; j++)
	    dest.p[dest.stride * i + j] =
	       255 - src_rect.pixels[src_rect.stride * i + j].r;
   }

   if (move_heat)
      pix2heat2(fb, board,
		dest_x, dest_y,
		dest_x + src_rect.width, dest_y + src_rect.height);
}


Image *pick_image(rule_t *p)
{
   Image *r;
   int n = iclamp(R, p->image_window_size);

   switch (p->rule) {
    case rule_fuse:
    case rule_static:
    case rule_slip:
      r = &global_images[n];
      break;
    default:
      r = &global_images_small[n];
      break;
   }
   return r;
}
      

void
changed_gparam(int *gparam)
{
   if (&cmap.index == gparam) {
      cmap.index = iclamp(cmap.index, ncmaps);
      fade2cmap(&cmap);
   } else if (&rule.cycle_bkg == gparam ||
	      &rule.remap == gparam ||
	      &rule.randomized_underflow == gparam)
      *gparam = (*gparam)&1;
   else if (&rule.image_window_size == gparam) {
      if (*gparam > N_RAM_IMAGES)
	 *gparam = N_RAM_IMAGES;
      else if (*gparam < 1)
	 *gparam = 1;
   } else if (&rule.seq[0] == gparam) {
      seq_start(rule.seq);
   }
   
   if (&rule.mask == gparam)
      rule.mask = iclamp(rule.mask, max_heat);
   if (&rule.remap == gparam ||
	          &rule.mask == gparam) {
	   set_remap(rule.mask, rule.remap);
   }

   /* printf("changed gparam %#x to %d\n", gparam, *gparam); */
}


/* draw a bs-sized block centred under screen point (x,y), on the board
   cell the view actually draws there (tiled and mirrored views draw a
   smaller board several times) */
static void mouse_pen(board_t *b, int mask, int x, int y, int bs) {
  int bx, by, w, h;
  board_extent(rule.rule, &w, &h);
  screen_to_board(rule.rule, x, y, &bx, &by);
  bx -= bs / 2;
  by -= bs / 2;
  if (bx > w - bs) bx = w - bs;
  if (by > h - bs) by = h - bs;
  if (bx < 1) bx = 1;
  if (by < 1) by = 1;
  pen(b, mask, bx, by, bs);
}

void do_mouse(int x, int y) {
  switch (rule.rule) {
     case rule_rotorug:
        rule.bsize = iclamp(x, 320);
        if (0) {
           extern double spinner_time;
           spinner_time = x + y*10;
           rule.drift_time = x/32.0 + y;
        }
        break;
     case rule_rug:
        rule.speed = iclamp(x,320)/8-20;
        break;
     case rule_rug_brain:
        mouse_pen(&board2[dbuf], 1, x, y, 10);
        break;
     case rule_rd:
        mouse_pen(&board[dbuf], 0, x, y, 5);
        break;
     default:
        mouse_pen(&board[dbuf], rule.mask, x, y, 12);
        break;
   }
}



#if mac_bomb
static long start_time;
void begin_timer() {
  start_time = TickCount();
}
double end_timer() {
  return (TickCount() - start_time) / 60.0; /* just a guess */
}
#elif win_bomb
#else
#include <sys/time.h>

static struct timeval start_time;

void
begin_timer()
{
   struct timezone tzp;
   gettimeofday(&start_time, &tzp);
}

double
end_timer()
{
   static struct timeval end_time;
   struct timezone tzp;
   double t;
   gettimeofday(&end_time, &tzp);
   return
      ((end_time.tv_sec - start_time.tv_sec) +
       (end_time.tv_usec - start_time.tv_usec) * 1e-6);
}
#endif

void step_rule_rug(int frame, rule_t *p, image8_t *fb);
void step_rule_rug2(int frame, rule_t *p, image8_t *fb);
void step_rule_rug3(int frame, rule_t *p, image8_t *fb);
void step_rule_static(int frame, rule_t *p, image8_t *fb);
void step_rule_rotorug(int frame, rule_t *p, image8_t *fb);
void step_rule_acidlife1(int frame, rule_t *p, image8_t *fb);
void step_rule_acidlife2(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_anneal(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_anneal2(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_rug(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_brain(int frame, rule_t *p, image8_t *fb);
void step_rule_shade(int frame, rule_t *p, image8_t *fb);
void step_rule_wave(int frame, rule_t *p, image8_t *fb);
void step_rule_quad(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_image(int frame, rule_t *p, image8_t *fb);
void step_rule_slip(int frame, rule_t *p, image8_t *fb);
void step_rule_fuse(int frame, rule_t *p, image8_t *fb);
void step_rule_iris(int frame, rule_t *p, image8_t *fb);
void step_rule_garden(int frame, rule_t *p, image8_t *fb);
void step_rule_ribbons(int frame, rule_t *p, image8_t *fb);
void step_rule_rug_multi(int frame, rule_t *p, image8_t *fb);
void step_rule_rd(int frame, rule_t *p, image8_t *fb);
void step_rule_rd2(int frame, rule_t *p, image8_t *fb);

#if sdl_bomb
/* sound patches with a change route (listen mode) change the palette when
   the music changes character.  in auto mode the view changes at its own
   pace instead of bomb's timed changes (pace.c, pace_frame below). */
int patch_change_active(void);
static time_t last_look_change = 0;

static volatile int section_pending = 0;

/* called from the sound frame; the change itself happens in bomb_work just
   before change_rules, so the board is converted to the new rule */
void sound_section_change(void) {
   section_pending = 1;
}

/* where auto mode would make a whole new look: sometimes a child of
   liked looks instead, more often as more looks are liked (at most half
   the time).  1 if it bred */
int bomb_breed_held(int hold_view);
static int maybe_breed(int hold_view) {
   double p;
   breed_load();
   p = breed_likes() / 20.0;
   if (p > 0.33) p = 0.33;           /* or liked views are all there is */
   return (R % 1000) < 1000 * p && bomb_breed_held(hold_view);
}

int bomb_section_count = 0;      /* glyphs.c starts the auto camera on one */
extern int rot_active;
int glyph_auto_showing(void);   /* glyphs.c: auto mode's own camera/word */

static void do_section_change(void) {
   section_pending = 0;
   bomb_section_count++;
   last_look_change = time(0);
   if (rot_active || glyph_auto_showing()) {   /* a rotation's cuts, or auto
                                         mode's camera or word, are the
                                         view: only the palette changes */
      if (auto_mode) {
	 distrib(distrib_new, 0, &cmap, 0);
	 fade2cmap(&cmap);
      }
      return;
   }
   if (chimera_on) {                  /* a chimera turns at sections instead */
      if (frame != chimera_frame0)    /* (not the section that bred it) */
	 chimera_section = 1;
      return;
   }
   if (bomb_black()) return;
   distrib(distrib_new, 0, &cmap, 0);
   fade2cmap(&cmap);
}

/* may bomb's own timed changes run now?  in listen mode the pace changes
   the look, and only during a rotation do palettes and drift go on, when
   no section has come for 30 s (up to 60 s in calm music) */
static int timed_changes_allowed(void) {
   if (!patch_change_active() || !auto_mode) return 1;
   extern cut_state_t rot_cut_st;
   if (!rot_active) return 0;
   if (!last_look_change) last_look_change = time(0);
   /* steady songs can go minutes without a section: don't sit that long */
   return time(0) - last_look_change >= 30 + 30 * cut_calm(&rot_cut_st);
}
#else
static int timed_changes_allowed(void) { return 1; }
#endif

int self_play_enabled = !use_guile;

#if sdl_bomb
/* ---- breeding --------------------------------------------------------- */

int look_bred = 0;              /* a bred look is on screen */
static int bred_view = -1;      /* the view it was bred on */
int warp_style_get(void);
void warp_style_set(int s);
int scope_get(void);
void scope_set(int s);
int motion_get(void);
void motion_set(int on);
int vivid_get(void);
void vivid_set(int on);
void vivid_pick(void);
int mirrors_get(void);
int tunnel_get(void);
void effects_set(int folds, int tunnel);

void bomb_current_look(look_t *l) {
  memset(l, 0, sizeof *l);
  l->rule = rule;
  l->cmap = cmap;
  l->warp = warp_style_get();
  l->shape = scope_get();
  l->motion = motion_get();
  l->vivid = vivid_get();
  l->mirrors = mirrors_get();
  l->tunnel = tunnel_get();
}


/* switches for the headless checks; ignored unless BOMB_TEST is set, so a
   stray variable in a show's environment changes nothing */
static const char *test_env(const char *name) {
  static int on = -1;
  if (on < 0) on = getenv("BOMB_TEST") != 0;
  return on ? getenv(name) : 0;
}

/* which views may be parents: none the -rule mask leaves out, only the
   current one while the view is locked, and not the one the pace leaves */
static int breed_hold_view = 0;
static int breed_not_view = -1;
static int breed_view_ok(int r) {
  if (breed_hold_view && r != rule.rule) return 0;
  if (r == breed_not_view) return 0;
  return r == rule_iris || r == rule_garden || r == rule_ribbons ||
         ((1 << r) & rule_mask);
}

int breed_pending = 0;          /* F8: breed at the next safe point */
static int breed_pending_key = 0;       /* breeding from F8 right now */

/* puts a whole look on screen (at the safe point, so change_rules sees a
   change of view) */
void seq_validate(int *seq_p);
static void apply_look(const look_t *l) {
  rule = l->rule;
  seq_validate(rule.seq);       /* a look saved by another install */
  set_remap(rule.mask, rule.remap);
  cmap = l->cmap;
  cmap.index = iclamp(cmap.index, ncmaps);
  cmap.index2 = iclamp(cmap.index2, ncmaps);
  fade2cmap(&cmap);
  warp_style_set(l->warp);
  scope_set(l->shape);
  motion_set(l->motion);
  vivid_set(l->vivid);
  if (!rot_active) effects_set(l->mirrors, l->tunnel);   /* cuts share them */
}

/* chimera: two looks of different views that take turns, a phrase each */
int chimera_on = 0;
static look_t chimera_half[2];
static int chimera_which = 0, chimera_beats0 = 0, chimera_section = 0,
           chimera_turns = 0, chimera_frame0 = -1;
#define CHIMERA_TURNS 4         /* each half shows twice, then it ends */
static time_t chimera_t0 = 0;
extern int grid_beat_count;             /* sdl_audio.c: beats on the grid */

static void chimera_start(const look_t *a, const look_t *b) {
  breed_graft(a, b, &chimera_half[0]);  /* A's view with B's traits */
  chimera_half[1] = *b;                 /* B's view, the same traits */
  chimera_which = 0;
  chimera_beats0 = grid_beat_count;
  chimera_t0 = time(0);
  chimera_section = 0;
  chimera_turns = 0;
  chimera_frame0 = frame;
  apply_look(&chimera_half[0]);
  chimera_on = 1;
}

/* symbiote (experiment): view B runs underneath, on its own copy of the
   boards, and its picture is stamped into the view on screen on beats */
int symbiote_on = 0;
static int symb_slow = 0;       /* views that proved too slow underneath:
                                   auto mode no longer picks them */
static int symb_boards = 7;     /* which boards B uses: 1 board, 2 board2,
                                   4 board3 */
static int *symb_remap_a = 0, *symb_remap_b = 0;  /* cached remap tables */
static int symb_nostamp = 0;
double symbiote_ms = 0;         /* its average cost per frame */
int symbiote_isolation_failures = 0, symbiote_stamps = 0;
static look_t symb_b;
/* the view running underneath, -1 if none (for the frame log) */
int bomb_symbiote_view(void) { return symbiote_on ? symb_b.rule.rule : -1; }
static board_t *symb_store = 0, *symb_save = 0;   /* 6 boards each */
static int symb_dbuf = 0, symb_last_beat = 0, symb_top_view = 0;
static unsigned char symb_pix[320 * 200];
static image8_t symb_fb;
static double symb_acc_ms = 0, symb_acc_t = 0;
/* the reveal is the response to each beat as an impulse: an energy
   store the beat kicks (by how hard the bass hits), decaying over
   symb_fade seconds, followed by a smoother that gives the rise its
   attack.  Close beats add up rather than restart it.  Fade and attack
   are chosen per symbiote, so some are quick flickers and some slow
   dissolves */
static double symb_energy = 0, symb_reveal = 0, symb_fade = 0.8,
              symb_attack = 0.06;
/* can this view run underneath another?  only views that keep all their
   state in the boards and their frame */
static int underneath_ok(int r) {
  if ((symb_slow >> r & 1) && !breed_pending_key) return 0;
  switch (r) {
  case rule_rug: case rule_rug2: case rule_rug3: case rule_static:
  case rule_acidlife1: case rule_acidlife2: case rule_rug_anneal:
  case rule_rug_anneal2: case rule_rug_rug: case rule_rug_brain:
  case rule_rug_multi: case rule_rd: case rule_rd2:
  case rule_iris: case rule_garden: case rule_ribbons:    /* keep their own state, apart from the boards */
    return 1;
  }
  return 0;
}

static void step_underneath(int r, rule_t *p, image8_t *f) {
  switch (r) {
  case rule_rug: step_rule_rug(frame, p, f); break;
  case rule_rug2: step_rule_rug2(frame, p, f); break;
  case rule_rug3: step_rule_rug3(frame, p, f); break;
  case rule_static: step_rule_static(frame, p, f); break;
  case rule_acidlife1: step_rule_acidlife1(frame, p, f); break;
  case rule_acidlife2: step_rule_acidlife2(frame, p, f); break;
  case rule_rug_anneal: step_rule_rug_anneal(frame, p, f); break;
  case rule_rug_anneal2: step_rule_rug_anneal2(frame, p, f); break;
  case rule_rug_rug: step_rule_rug_rug(frame, p, f); break;
  case rule_rug_brain: step_rule_rug_brain(frame, p, f); break;
  case rule_rug_multi: step_rule_rug_multi(frame, p, f); break;
  case rule_rd: step_rule_rd(frame, p, f); break;
  case rule_rd2: step_rule_rd2(frame, p, f); break;
  case rule_iris: step_rule_iris(frame, p, f); break;
  case rule_garden: step_rule_garden(frame, p, f); break;
  case rule_ribbons: step_rule_ribbons(frame, p, f); break;
  }
}

/* which boards a view's step uses (the isolation check below catches a
   view that writes one not listed) */
static int view_boards(int r) {
  switch (r) {
  case rule_iris: case rule_garden: case rule_ribbons: return 0;
  case rule_rug: case rule_rug2: case rule_rug3: return 1;
  case rule_static: return 2;
  case rule_acidlife1: case rule_acidlife2: case rule_rug_rug:
  case rule_rug_brain: case rule_rug_multi: return 3;
  }
  return 7;                     /* anneal, rd */
}

static void boards_to(board_t *d, int which) {
  if (which & 1) memcpy(d, board, 2 * sizeof(board_t));
  if (which & 2) memcpy(d + 2, board2, 2 * sizeof(board_t));
  if (which & 4) memcpy(d + 4, board3, 2 * sizeof(board_t));
}
static void boards_from(const board_t *s, int which) {
  if (which & 1) memcpy(board, s, 2 * sizeof(board_t));
  if (which & 2) memcpy(board2, s + 2, 2 * sizeof(board_t));
  if (which & 4) memcpy(board3, s + 4, 2 * sizeof(board_t));
}

/* a fingerprint of everything the view on screen keeps: all the boards,
   the remap table, the visible frame, the rule and the palette.  B's step must leave
   it as it was */
static unsigned long top_state_sum(void) {
  const unsigned char *p[6];
  int n[6], i, k;
  unsigned long h = 5381;
  p[0] = (const unsigned char *) board; n[0] = 2 * sizeof(board_t);
  p[1] = (const unsigned char *) board2; n[1] = 2 * sizeof(board_t);
  p[2] = (const unsigned char *) board3; n[2] = 2 * sizeof(board_t);
  p[3] = (const unsigned char *) remap; n[3] = sizeof remap;
  p[4] = (const unsigned char *) &rule; n[4] = sizeof rule;
  p[5] = (const unsigned char *) &cmap; n[5] = sizeof cmap;
  for (k = 0; k < 6; k++)
    for (i = 0; i < n[k]; i += 3) h = h * 33 + p[k][i];
  for (i = 0; i < fb.height; i++)
    for (k = 0; k < fb.width; k += 3) h = h * 33 + fb.p[i * fb.stride + k];
  return h;
}

/* prev: the view on screen until now, whose layout the boards hold */
static int symbiote_start(const look_t *a, const look_t *b, int prev) {
  int ad = dbuf;
  rule_t keep = rule;
  if (!symb_store) symb_store = malloc(6 * sizeof(board_t));
  if (!symb_save) symb_save = malloc(6 * sizeof(board_t));
  if (!symb_remap_a) symb_remap_a = malloc(sizeof remap);
  if (!symb_remap_b) symb_remap_b = malloc(sizeof remap);
  if (!symb_store || !symb_save || !symb_remap_a || !symb_remap_b) return 0;
  symb_b = *b;
  symb_boards = view_boards(b->rule.rule);
  symb_fb.p = symb_pix;
  symb_fb.width = 320; symb_fb.height = 200; symb_fb.stride = 320;
  memset(symb_pix, 0, sizeof symb_pix);
  if (symb_boards) {
    /* B starts from the picture on screen, converted from the view that
       drew it to B's own layout, with B's settings */
    boards_to(symb_save, 7);
    rule = b->rule;
    change_rules(prev, b->rule.rule, &fb);
    boards_to(symb_store, 7);
    symb_dbuf = dbuf;
    boards_from(symb_save, 7);
    dbuf = ad;
    rule = keep;
  }
  set_remap(b->rule.mask, b->rule.remap);
  memcpy(symb_remap_b, remap, sizeof remap);
  apply_look(a);
  symb_nostamp = test_env("SYMB_NOSTAMP") != 0;
  symb_last_beat = grid_beat_count;
  symb_top_view = a->rule.rule;
  symb_reveal = symb_energy = 0;
  symb_fade = 0.4 + (R % 1000) / 1000.0 * 1.4;     /* 0.4 - 1.8 s */
  symb_attack = 0.03 + (R % 1000) / 1000.0 * 0.12; /* 30 - 150 ms */
  symb_acc_ms = symb_acc_t = 0;
  symbiote_ms = 0;
  symbiote_on = 1;
  return 1;
}

/* B's steps for this frame, then a stamp on a beat */
static void symbiote_frame(int steps) {
  struct timeval t0, t1;
  struct timezone tz;
  int ad;
  unsigned long before = 0;
  static int check = -1;
  if (!symbiote_on) return;
  if (look_bred != BK_SYMBIOTE || rule.rule != symb_top_view) {
    symbiote_on = 0;                   /* something else changed the look */
    if (look_bred == BK_SYMBIOTE) look_bred = BK_NONE;
    return;
  }
  if (check < 0) check = test_env("SYMB_CHECK") != 0;
  while (steps-- > 0) {
    if (check) before = top_state_sum();
    gettimeofday(&t0, &tz);            /* the cost, without the check */
    if (!symb_boards) {                  /* iris, garden: no boards to swap */
      hidden_cmap = &symb_b.cmap;
      step_underneath(symb_b.rule.rule, &symb_b.rule, &symb_fb);
      hidden_cmap = 0;
    } else {
      ad = dbuf;
      memcpy(symb_remap_a, remap, sizeof remap);   /* A's, as it is now */
      boards_to(symb_save, symb_boards);
      boards_from(symb_store, symb_boards);
      dbuf = symb_dbuf;
      memcpy(remap, symb_remap_b, sizeof remap);
      step_underneath(symb_b.rule.rule, &symb_b.rule, &symb_fb);
      boards_to(symb_store, symb_boards);
      symb_dbuf = dbuf;
      boards_from(symb_save, symb_boards);
      dbuf = ad;
      memcpy(remap, symb_remap_a, sizeof remap);
    }
    gettimeofday(&t1, &tz);
    symb_acc_ms += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_usec - t0.tv_usec) / 1000.0;
    if (check && top_state_sum() != before) symbiote_isolation_failures++;
  }
  symb_acc_t += fps > 1 ? 1.0 / fps : 1.0 / 60;
  if (symb_acc_t >= 1.0) {             /* average over a second */
    symbiote_ms = symb_acc_ms / (symb_acc_t * (fps > 1 ? fps : 60));
    symb_acc_ms = symb_acc_t = 0;
    if (symbiote_ms > 4.0) {           /* too slow: end it, and keep this
                                          view out of auto mode's picks */
      symbiote_on = 0;
      symb_slow |= 1 << symb_b.rule.rule;
      look_bred = BK_GRAFT;
      return;
    }
  }
  {
    double dt = fps > 1 ? 1.0 / fps : 1.0 / 60;
    if (grid_beat_count != symb_last_beat && !symb_nostamp) {
      double hit = 0.6 + 0.4 * analysis_get()->bass_rel;   /* 0.6 - 1 */
      symb_last_beat = grid_beat_count;
      glyph_imprint_from(symb_pix, 320, 200, 0.35);   /* a lighter seed */
      symb_energy += hit;
      symbiote_stamps++;
    }
    symb_energy *= exp(-dt / (symb_fade / 3));
    symb_reveal += (symb_energy - symb_reveal) * (1 - exp(-dt / symb_attack));
    if (symb_reveal > 1) symb_reveal = 1;            /* overlapping beats saturate */
  }
}

/* for the display: the hidden view's picture and how much of it shows
   right now (0 when no symbiote) */
const unsigned char *symbiote_reveal(double *alpha) {
  *alpha = symbiote_on && look_bred == BK_SYMBIOTE ? symb_reveal : 0;
  return symb_pix;
}

/* cut rotation: up to ROT_MAX looks whose views keep running, hidden,
   as a symbiote's does, with hard cuts between them.  The slot on screen
   lives in the real globals; each hidden slot keeps its own boards,
   dbuf, remap and frame, and is swapped in to step.  Iris and the garden have no boards */
#define ROT_MAX 4
typedef struct {
  look_t look;
  int live;                     /* may run hidden (underneath_ok) */
  int boards;                   /* view_boards; 0 = none */
  int dbuf;
  board_t *store;               /* 6 boards, when it has boards */
  int *remap;
  unsigned char pix[320 * 200];
  image8_t fb;
  double acc_ms;                /* its cost this second */
  double flat_t;                /* how long its picture has been flat */
  int revives;                  /* noise fills it needed */
} rot_slot_t;
int rot_active = 0, rot_n = 0, rot_on_screen = 0;
double rot_ms = 0;              /* the hidden views' cost per frame, 1 s mean */
int rot_isolation_failures = 0, rot_stamps = 0;
void (*rot_test_hook)(void) = 0;   /* headless checks: at the safe point */
static rot_slot_t *rot_slot[ROT_MAX];
static board_t *rot_save = 0;   /* the screen's boards while one steps */
static int *rot_remap_save = 0;
static int rot_view = -1;       /* the view on screen, to notice others */
static int rot_cut_frame = 0;   /* a cut brought its own boards: no
                                   change_rules this frame */
static double rot_acc_ms = 0, rot_acc_t = 0;
static int rot_frames = 0;
static int rot_beat = 0;        /* this frame's get_beat, from bomb_work */
int rot_cut_count = 0;          /* cuts so far, and when the last was */
double rot_last_cut_t = 0;
#define ROT_AGO 8               /* the look each recent cut left, for votes */
static struct { double t; look_t look; } rot_ago[ROT_AGO];
static int rot_ago_n = 0;
static double rot_clock(void) {
  struct timeval tv;
  gettimeofday(&tv, 0);
  return tv.tv_sec + tv.tv_usec / 1e6;
}
void rot_end(void);
void rot_drop(int slot);
int glyph_replay(void);
int sound_dest_replay(int boards);
void sound_dest_replay_clear(void);

static void rot_free(rot_slot_t *s) {
  if (!s) return;
  free(s->store);
  free(s->remap);
  free(s);
}

static void fb_to(unsigned char *d) {
  int y;
  for (y = 0; y < 200 && y < fb.height; y++)
    memcpy(d + y * 320, fb.p + y * fb.stride, fb.width < 320 ? fb.width : 320);
}
static void fb_from(const unsigned char *s) {
  int y;
  for (y = 0; y < 200 && y < fb.height; y++)
    memcpy(fb.p + y * fb.stride, s + y * 320, fb.width < 320 ? fb.width : 320);
}

/* looks[0] is the look on screen; the others start from its picture,
   converted to their own views.  Views that can't run hidden, and a
   second look of a view already in, are left out (the one on screen
   stays until the first cut leaves it), so each cut changes the view.
   Returns how many views it kept; 0 = refused */
int rot_start(const look_t *looks, int n) {
  int i, used = 0, prev = rule.rule, ad = dbuf;
  rule_t keep = rule;
  if (rot_active) rot_end();
  if (n > ROT_MAX) n = ROT_MAX;
  if (n < 2) return 0;
  if (chimera_on || symbiote_on) {      /* they own the view too */
    chimera_on = symbiote_on = 0;
    if (look_bred == BK_CHIMERA || look_bred == BK_SYMBIOTE) look_bred = BK_NONE;
  }
  rot_save = malloc(6 * sizeof(board_t));
  rot_remap_save = malloc(sizeof remap);
  if (!rot_save || !rot_remap_save) { rot_end(); return 0; }
  boards_to(rot_save, 7);
  memcpy(rot_remap_save, remap, sizeof remap);
  rot_n = 0;
  for (i = 0; i < n; i++) {
    int v = looks[i].rule.rule;
    rot_slot_t *s;
    if (i > 0 && (!underneath_ok(v) || (used >> v & 1)))
      continue;
    s = calloc(1, sizeof *s);
    if (!s) break;
    s->look = looks[i];
    s->live = underneath_ok(v);
    s->boards = view_boards(v);
    s->fb.p = s->pix;
    s->fb.width = 320; s->fb.height = 200; s->fb.stride = 320;
    if (s->live && s->boards) {
      s->store = malloc(6 * sizeof(board_t));
      s->remap = malloc(sizeof remap);
      if (!s->store || !s->remap) { rot_free(s); break; }
    }
    used |= 1 << v;
    if (i > 0) {
      fb_to(s->pix);
      if (s->boards) {
        /* as a symbiote: the picture on screen, converted from the view
           that drew it to this one's layout, with its settings */
        rule = looks[i].rule;
        change_rules(prev, v, &fb);
        boards_to(s->store, 7);
        s->dbuf = dbuf;
        boards_from(rot_save, 7);
        dbuf = ad;
        rule = keep;
        set_remap(looks[i].rule.mask, looks[i].rule.remap);
        memcpy(s->remap, remap, sizeof remap);
      }
    }
    rot_slot[rot_n++] = s;
  }
  memcpy(remap, rot_remap_save, sizeof remap);
  rot_active = 1;               /* so rot_end frees what was made */
  if (rot_n < 2) { rot_end(); return 0; }
  rot_on_screen = 0;
  rot_view = rule.rule;
  rot_cut_frame = 0;
  rot_ms = rot_acc_ms = rot_acc_t = 0;
  return rot_n;
}

/* a hidden view runs to the music too: this frame's splashes, specks
   and glyph imprints land in it as they landed in the view on screen,
   in its own boards and layout (they are swapped in) */
static void rot_stamp(rot_slot_t *s) {
  rule_t keep = rule;
  image8_t f = fb;
  rule = s->look.rule;
  fb = s->fb;
  rot_stamps += glyph_replay();
  rot_stamps += sound_dest_replay((s->boards & 1) != 0);
  rule = keep;
  fb = f;
}

/* each frame bomb_work moves the rule on screen with the beat (speed)
   and its hot/cool cycle (floor); a hidden view's rule moves the same */
static void rot_drive(rule_t *r) {
  extern int patch_speed_active;
  int n = r->hot + r->cool;
  r->floor = n ? (frame % n) > r->hot : 0;
  if (sound_present)
    r->speed = r->speed_base -
               r->speed_beat_size * rot_beat / (patch_speed_active ? 40 : 3);
  else if (0 == r->speed_beat_speed)
    r->speed = r->speed_base;
  else
    r->speed = (int) (r->speed_base + 0.5 * r->speed_beat_size *
                      sin(2.0 * M_PI * frame / r->speed_beat_speed));
}

/* the fallback: a hidden view flat for 2 s (quiet music, nothing landing)
   gets fresh noise, like auto mode's fill of a boring screen */
static void rot_revive(rot_slot_t *s, double dt) {
  int i, lo = 255, hi = 0, x, y;
  board_t *b = &s->store[s->dbuf];
  for (i = 0; i < 320 * 200; i += 7) {
    if (s->pix[i] < lo) lo = s->pix[i];
    if (s->pix[i] > hi) hi = s->pix[i];
  }
  if (hi - lo > 2) {
    s->flat_t = 0;
    return;
  }
  if ((s->flat_t += dt) < 2.0) return;
  s->flat_t = 0;
  s->revives++;
  for (y = 1; y <= YSIZE; y++)
    for (x = 1; x <= XSIZE; x++)
      (*b)[x][y] = R;
}

/* for the checks: how many noise fills a slot needed, and its view */
int rot_slot_info(int k, int *view) {
  if (k < 0 || k >= rot_n) return -1;
  *view = rot_slot[k]->look.rule.rule;
  return rot_slot[k]->revives;
}

/* the hidden views' steps for this frame */
void rot_frame(int steps) {
  struct timeval t0, t1, s0, s1;
  struct timezone tz;
  int i, ad, which = 0, any = 0, first = 1;
  unsigned long before = 0;
  static int check = -1;
  rot_cut_frame = 0;            /* a cut's skip lasts to the next safe point */
  if (!rot_active) return;
  if (rule.rule != rot_view) {  /* something else changed the view */
    rot_end();
    return;
  }
  if (check < 0) check = test_env("ROT_CHECK") != 0;
  for (i = 0; i < rot_n; i++)
    if (i != rot_on_screen && rot_slot[i]->live) {
      which |= rot_slot[i]->boards;
      any = 1;
    }
  while (any && steps-- > 0) {
    if (check) before = top_state_sum();
    gettimeofday(&t0, &tz);            /* the cost, without the check */
    ad = dbuf;
    if (which) {                       /* the screen's, kept once */
      boards_to(rot_save, which);
      memcpy(rot_remap_save, remap, sizeof remap);
    }
    for (i = 0; i < rot_n; i++) {
      rot_slot_t *s = rot_slot[i];
      if (i == rot_on_screen || !s->live) continue;
      gettimeofday(&s0, &tz);
      if (first) rot_drive(&s->look.rule);
      if (!s->boards) {                /* iris, garden: no boards to swap */
        if (first) rot_stamp(s);
        hidden_cmap = &s->look.cmap;
        step_underneath(s->look.rule.rule, &s->look.rule, &s->fb);
        hidden_cmap = 0;
      } else {
        boards_from(s->store, s->boards);
        dbuf = s->dbuf;
        memcpy(remap, s->remap, sizeof remap);
        if (first) rot_stamp(s);
        step_underneath(s->look.rule.rule, &s->look.rule, &s->fb);
        boards_to(s->store, s->boards);
        s->dbuf = dbuf;
      }
      gettimeofday(&s1, &tz);
      s->acc_ms += (s1.tv_sec - s0.tv_sec) * 1000.0 + (s1.tv_usec - s0.tv_usec) / 1000.0;
    }
    if (which) {
      boards_from(rot_save, which);
      memcpy(remap, rot_remap_save, sizeof remap);
    }
    dbuf = ad;
    gettimeofday(&t1, &tz);
    rot_acc_ms += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_usec - t0.tv_usec) / 1000.0;
    if (check && top_state_sum() != before) rot_isolation_failures++;
    first = 0;
  }
  sound_dest_replay_clear();
  if (++rot_frames % 8 == 0)            /* a few times a second */
    for (i = 0; i < rot_n; i++)
      if (i != rot_on_screen && rot_slot[i]->live && rot_slot[i]->boards)
        rot_revive(rot_slot[i], 8 * (fps > 1 ? 1.0 / fps : 1.0 / 60));
  rot_acc_t += fps > 1 ? 1.0 / fps : 1.0 / 60;
  if (rot_acc_t >= 1.0) {               /* average over a second */
    int slow = -1;
    rot_ms = rot_acc_ms / (rot_acc_t * (fps > 1 ? fps : 60));
    for (i = 0; i < rot_n; i++) {
      if (i != rot_on_screen && rot_slot[i]->live &&
          (slow < 0 || rot_slot[i]->acc_ms > rot_slot[slow]->acc_ms))
        slow = i;
      rot_slot[i]->acc_ms = 0;
    }
    rot_acc_ms = rot_acc_t = 0;
    if (rot_ms > 4.0 && slow >= 0) {  /* too slow: the slowest leaves, and
                                          auto mode no longer picks it */
      symb_slow |= 1 << rot_slot[slow]->look.rule.rule;
      rot_drop(slow);
    }
  }
}

/* puts a slot on screen, at once: no melt, no palette fade */
void rot_cut(int k) {
  rot_slot_t *o, *s;
  int from = rot_on_screen;
  if (!rot_active || k < 0 || k >= rot_n || k == from) return;
  if (rule.rule != rot_view) {  /* something else changed the view: its
                                   boards need change_rules, not a slot */
    rot_end();
    rot_cut_frame = 0;
    return;
  }
  o = rot_slot[from];
  s = rot_slot[k];
  rot_last_cut_t = rot_clock();
  rot_ago[rot_ago_n % ROT_AGO].t = rot_last_cut_t;
  bomb_current_look(&rot_ago[rot_ago_n++ % ROT_AGO].look);
  rot_cut_count++;
  if (o->live) {                       /* keep how it has drifted */
    o->look.rule = rule;
    o->look.cmap = cmap;
    o->look.warp = warp_style_get();
    o->look.shape = scope_get();
    o->look.motion = motion_get();
    o->look.vivid = vivid_get();
    if (o->boards) {
      boards_to(o->store, 7);
      o->dbuf = dbuf;
      memcpy(o->remap, remap, sizeof remap);
    }
    fb_to(o->pix);
  }
  if (s->boards) {
    boards_from(s->store, 7);
    dbuf = s->dbuf;
  }
  fb_from(s->pix);
  {
    extern double sdl_blend_next;
    extern cut_state_t rot_cut_st;
    sdl_blend_next = 1 + cut_calm(&rot_cut_st);   /* calm: a slower melt */
  }
  apply_look(&s->look);           /* melts and fades as any view change */
  if (s->boards) memcpy(remap, s->remap, sizeof remap);
  rot_on_screen = k;
  rot_view = rule.rule;
  rot_cut_frame = 1;
  if (!o->live) rot_drop(from);         /* it couldn't run hidden */
}

/* takes a slot out; the rotation ends when one is left */
void rot_drop(int k) {
  rot_slot_t *p;
  int i;
  if (!rot_active || k < 0 || k >= rot_n) return;
  p = rot_slot[k];
  if (k == rot_on_screen) {            /* leave it first */
    rot_cut(k == 0 ? 1 : 0);
    for (k = 0; k < rot_n && rot_slot[k] != p; k++) ;
    if (!rot_active || k >= rot_n) return;   /* the cut dropped it */
  }
  rot_free(p);
  for (i = k; i < rot_n - 1; i++) rot_slot[i] = rot_slot[i + 1];
  rot_slot[--rot_n] = 0;
  if (rot_on_screen > k) rot_on_screen--;
  if (rot_n <= 1) rot_end();
}

/* keeps what's on screen, frees the rest */
void rot_end(void) {
  int i;
  for (i = 0; i < ROT_MAX; i++) { rot_free(rot_slot[i]); rot_slot[i] = 0; }
  free(rot_save); rot_save = 0;
  free(rot_remap_save); rot_remap_save = 0;
  rot_active = rot_n = rot_on_screen = 0;
  rot_ms = 0;
}

/* the look on screen secs ago: the one the first cut since then left,
   else the one on screen now */
void bomb_look_ago(double secs, look_t *out) {
  double t = rot_clock() - secs;
  int i, k = -1;
  for (i = rot_ago_n - 1; i >= 0 && i >= rot_ago_n - ROT_AGO &&
                          rot_ago[i % ROT_AGO].t > t; i--)
    k = i;
  if (k >= 0) *out = rot_ago[k % ROT_AGO].look;
  else bomb_current_look(out);
}

/* ---- the cut rotation in auto mode ------------------------------------ */

cut_state_t rot_cut_st;         /* entering, leaving and cues (cut.c) */
static int rot_cut_on = 0;      /* auto mode, view unlocked, last frame */
static int rot_last_beats = 0;
static double rot_note_vel = 0; /* this frame's strongest note */
int pace_jump = 0;              /* the loudness jumped this frame */
static int rot_disliked = -1;   /* a view a vote wants out */

/* before the sound frame clears them: this frame's notes, and a jump */
void rot_notes(void) {
  const analysis_t *a = analysis_get();
  int i;
  pace_jump = a->jump;
  rot_note_vel = 0;
  for (i = 0; i < a->n_notes; i++)
    if (a->notes[i].vel > rot_note_vel) rot_note_vel = a->notes[i].vel;
}

/* a dislike during a rotation also takes that view out (at the safe
   point) */
void bomb_rot_disliked(int view) {
  if (rot_active) rot_disliked = view;
}

static int rot_used = 0;        /* views already picked */
static int rot_pick_ok(int r) {
  return !(rot_used >> r & 1) && underneath_ok(r) &&
         (r == rule_iris || r == rule_garden || r == rule_ribbons ||
         ((1 << r) & rule_mask));
}

/* the look on screen and 1-3 looks of other views that can run hidden,
   chosen as auto mode chooses: a liked look (never a disliked one) as
   often as it would breed, else a fresh random look */
static int rot_pick_looks(look_t *l) {
  int want = 2 + breed_rnd() % 3, n = 1, tries;
  int fill = delayed_fill, keep_p1 = p1, image = current_image;
  int *rm = malloc(sizeof remap);
  double p;
  if (!rm) return 0;
  memcpy(rm, remap, sizeof remap);   /* distrib sets them for its rule */
  bomb_current_look(&l[0]);
  rot_used = 1 << rule.rule;
  breed_load();
  p = breed_likes() / 20.0;
  if (p > 0.5) p = 0.5;
  for (tries = 0; n < want && tries < 20; tries++) {
    const look_t *m = (breed_rnd() % 1000) < 1000 * p
                    ? breed_mate(&l[0], breed_rnd, rot_pick_ok) : 0;
    if (m) l[n] = *m;
    else {
      l[n] = l[0];
      distrib(distrib_new, &l[n].rule, 0, 0);
      if (!rot_pick_ok(l[n].rule.rule)) continue;
      if (l[n].rule.rule == rule_acidlife1)   /* as self_play does */
        l[n].cmap.cmap = cmap_split;
      else
        distrib(distrib_new, 0, &l[n].cmap, 0);
    }
    rot_used |= 1 << l[n].rule.rule;
    n++;
  }
  memcpy(remap, rm, sizeof remap);
  free(rm);
  delayed_fill = fill;
  p1 = keep_p1;
  current_image = image;
  return n;
}

static int rot_find(int view) {
  int k;
  for (k = 0; k < rot_n; k++)
    if (rot_slot[k]->look.rule.rule == view) return k;
  return -1;
}

/* each frame at the safe point.  In auto mode with the view unlocked:
   starts a rotation when the music turns intense, ends it as it calms
   or goes silent, cuts on its cue and refreshes its views and cue
   every so often.  Auto mode turning off (a key)
   or the view lock ends it, and so does any other change of view */
static void rot_auto_step(void);

/* re-arms with a random kind, keeping the rest; cool: a rotation just
   ended, so the rest starts now */
static void rot_rearm(int cool) {
  double c = rot_cut_st.cool_until;
  cut_reset(&rot_cut_st, breed_rnd);
  rot_cut_st.cool_until = cool ? rot_clock() + cut_rest_secs(&rot_cut_st) : c;
}
void rot_auto_frame(void) {
  static int was = 0;
  rot_auto_step();
  /* a rotation ended (calm, silence, a drop to one view, another view
     change) with auto mode still on: the view on screen stays a while,
     as after any change, rather than auto's held-off change landing at
     once.  A rug_image flip from before the rotation is forgotten */
  if (was && !rot_active && auto_mode) {
    if (timer < 300) timer = 300;
    pop_back = 0;
  }
  was = rot_active;
}

/* F10: cut rotation on/off.  Off ends a running rotation at the next
   safe point (rot_auto_step sees it), the view on screen stays */
void bomb_cut_toggle(void) {
  extern void sdl_message(const char *fmt, ...);
  cut_enabled = !cut_enabled;
  sdl_message("cut rotation %s (F10)", cut_enabled ? "on" : "off");
}

extern double sdl_melt_clear_secs(void);   /* sdl.c: since the last melt */
static void rot_auto_step(void) {
  double t = rot_clock();
  const analysis_t *a = analysis_get();
  int beat = grid_beat_count != rot_last_beats, r, k, cut = 0;
  int on = auto_mode && self_play_enabled && !rule_lock && cut_enabled;
  /* the song so far, for its own bars and how calm it is: the tempo
     listen mode uses, and density (only aubio measures it) */
  cut_feed(&rot_cut_st, t, a->intensity, a->stretch, tempo_now(),
           analysis_has_aubio() ? a->density : -1);
  if (!on) {
    rot_last_beats = grid_beat_count;
    if (rot_cut_on) {
      int was = rot_active;
      if (rot_active) rot_end();
      rot_rearm(was);
    }
    rot_cut_on = 0;
    rot_disliked = -1;
    return;
  }
  if (!rot_cut_on) rot_rearm(0);
  rot_cut_on = 1;
  if (rot_active && rule.rule != rot_view) rot_end();  /* change_rules converts */
  if (rot_cut_st.active && !rot_active)        /* it ended some other way */
    rot_rearm(1);
  /* the view changed earlier this frame (self_play, a section, F8, ...):
     its boards are still in the old view's layout until change_rules,
     so a start waits for the next frame, which still sees this beat */
  if (!rot_active && rule.rule != old_rule) return;
  rot_last_beats = grid_beat_count;
  r = cut_update(&rot_cut_st, t, a->intensity, a->stretch, beat,
                 a->level < 1e-3, breed_rnd);
  if (r == CUT_ENTER) {
    extern int camera_active, word_active;
    look_t l[ROT_MAX];
    const char *cue = test_env("CUT_CUE");
    rot_disliked = -1;
    if (camera_active || word_active) {   /* they show in rug_image, which */
      rot_rearm(0);                       /* would end it: wait for them */
      return;
    }
    for (k = 0; cue && k < 4; k++)        /* headless checks: force a cue */
      if (!strcmp(cue, cut_cue_names[k])) rot_cut_st.cue = k;
    /* at least two views that keep running: one the screen can't run
       hidden leaves at the first cut */
    if (rot_start(l, rot_pick_looks(l)) < 3 - underneath_ok(rule.rule)) {
      if (rot_active) rot_end();
      rot_rearm(0);
    }
    rot_cut_st.last_slot = rot_on_screen;
    rot_cut_st.n_slots = rot_n;
    return;
  }
  if (r == CUT_LEAVE) {
    if (rot_active) rot_end();
    rot_disliked = -1;
    return;
  }
  if (r == CUT_REFRESH && rot_active) {
    /* still intense after a while: fresh views around the one on
       screen (rot_start lets the old ones go; the screen is untouched) */
    look_t l[ROT_MAX];
    rot_disliked = -1;
    if (rot_start(l, rot_pick_looks(l)) < 3 - underneath_ok(rule.rule)) {
      if (rot_active) rot_end();
      rot_rearm(1);
      return;
    }
    rot_cut_st.last_slot = rot_on_screen;
    rot_cut_st.n_slots = rot_n;
    return;
  }
  if (!rot_active) return;
  if (rot_disliked >= 0 && (k = rot_find(rot_disliked)) < 0)
    rot_disliked = -1;                  /* not in the rotation */
  else if (rot_disliked >= 0 && k != rot_on_screen) {
    rot_drop(k);
    rot_disliked = -1;
  } else if (rot_disliked >= 0 && t - rot_cut_st.last_cut >= cut_gap(&rot_cut_st)) {
    /* on screen: cut away first (within the cuts' gap), then drop it;
       of two views, the rotation ends on the other */
    if (rot_n > 2) {
      rot_cut_st.last_slot = rot_on_screen;
      rot_cut(cut_pick(&rot_cut_st, rot_n, -1, breed_rnd));
      if (rot_active && (k = rot_find(rot_disliked)) >= 0) rot_drop(k);
    } else
      rot_drop(k);
    rot_cut_st.last_cut = t;
    rot_disliked = -1;
    cut = 1;
  }
  if (!rot_active) { rot_rearm(1); return; }
  rot_cut_st.last_slot = rot_on_screen;   /* drops renumber the slots */
  rot_cut_st.n_slots = rot_n;
  if (cut_due(&rot_cut_st, t, beat, rot_note_vel, -1, sdl_melt_clear_secs()) &&
      !cut) {
    rot_cut(cut_pick(&rot_cut_st, rot_n, -1, breed_rnd));
    if (!rot_active) { rot_rearm(1); return; }
    rot_cut_st.last_slot = rot_on_screen;
    rot_cut_st.n_slots = rot_n;
  }
}

/* the rotation, for the ^F line (cut_status: "cutting: beat (lift)
   3 views 2.4ms calm 0.6", "holding: ...", "cut: lift armed, calm 0.6")
   or for a vote ("lift/beat"); "" when neither */
void bomb_cut_label(char *buf, int n, int vote) {
  const char *kind = cut_kind_names[rot_cut_st.kind & 1];
  if (rot_active && vote)
    snprintf(buf, n, "%s/%s", kind, cut_cue_names[rot_cut_st.cue & 3]);
  else if (rot_active || (!vote && (rot_cut_on || !cut_enabled)))
    cut_status(buf, n, &rot_cut_st, rot_active, rot_n, rot_ms,
               rot_cut_st.cool_until - rot_clock());
  else if (n > 0)
    buf[0] = 0;
}

/* plays a child of two liked looks; 0 if nothing has been liked yet.
   hold_view keeps the current view (the view lock).  Half the time, when
   a liked look of another view exists, the child is across views: a
   graft, a chimera or a symbiote */
int bomb_breed_held(int hold_view) {
  const look_t *a, *b, *mate;
  look_t mutant, child;
  const char *force = test_env("BREED_KIND");
  int prev_view = rule.rule;
  int kind = BK_SAME;
  breed_load();
  breed_hold_view = hold_view;
  if (!breed_parents(&a, &b, breed_rnd, breed_view_ok)) return 0;
  mate = breed_mate(a, breed_rnd, breed_view_ok);
  if (mate && (force ? strcmp(force, "same") != 0 : (breed_rnd() & 1)))
    kind = breed_kind(underneath_ok(mate->rule.rule), breed_rnd);
  if (mate && force && !strcmp(force, "graft")) kind = BK_GRAFT;
  if (mate && force && !strcmp(force, "chimera")) kind = BK_CHIMERA;
  if (mate && force && !strcmp(force, "symbiote")) kind = BK_SYMBIOTE;
  if (kind == BK_SYMBIOTE && !underneath_ok(mate->rule.rule)) {
    if (underneath_ok(a->rule.rule)) {   /* the other way round */
      const look_t *t = a; a = mate; mate = t;
    } else
      kind = BK_CHIMERA;
  }
  chimera_on = 0;
  symbiote_on = 0;
  if (kind == BK_GRAFT) {
    breed_graft(a, mate, &child);
    apply_look(&child);
  } else if (kind == BK_CHIMERA) {
    chimera_start(a, mate);
  } else if (kind == BK_SYMBIOTE) {
    look_t top;
    breed_graft(a, mate, &top);          /* A's view with B's traits */
    if (!symbiote_start(&top, mate, prev_view)) { apply_look(&top); kind = BK_GRAFT; }
  } else {
    /* the mutant: a fresh random look of the same view */
    mutant = *a;
    distrib(distrib_new | distrib_rule_lock, &mutant.rule, 0, 0);
    breed_child(a, b, &mutant, breed_rnd, &child);
    apply_look(&child);   /* also resets the remap the mutant's distrib set */
  }
  look_bred = kind;
  bred_view = rule.rule;
  return 1;
}

/* each frame at the safe point: a chimera switches halves every 16
   beats, at a section change, or after 20 s if the beats are slower than
   that.  It ends after CHIMERA_TURNS turns (and in listen mode the view
   then on screen gets its own 20-40 s), when the view is locked, or when anything
   else changes the look or the view; the look on screen then stays, no
   longer counted as bred */
void bomb_cross_frame(void) {
  int beats;
  /* another change of view replaced the bred look */
  if (look_bred && !chimera_on && !symbiote_on && rule.rule != bred_view)
    look_bred = BK_NONE;
  if (!chimera_on) return;
  if (look_bred != BK_CHIMERA ||
      rule.rule != chimera_half[chimera_which].rule.rule || rule_lock) {
    chimera_on = 0;
    if (look_bred == BK_CHIMERA) look_bred = BK_NONE;
    return;
  }
  beats = grid_beat_count - chimera_beats0;
  if (beats >= 16 || chimera_section || time(0) - chimera_t0 >= 20) {
    if (chimera_turns >= CHIMERA_TURNS) {
      chimera_on = 0;
      look_bred = BK_NONE;
      return;
    }
    chimera_turns++;
    chimera_half[chimera_which].rule = rule;   /* keep how it has drifted */
    chimera_which ^= 1;
    chimera_half[chimera_which].cmap = cmap;   /* palette changes carry over */
    apply_look(&chimera_half[chimera_which]);
    bred_view = rule.rule;
    chimera_beats0 = grid_beat_count;
    chimera_t0 = time(0);
    chimera_section = 0;
  }
}

pace_state_t pace_st;           /* how long this view stays (pace.c) */

int bomb_breed(int from_key) {
  int ok = bomb_breed_held(rule_lock != 0);
  if (ok && from_key) {          /* auto mode leaves the child a while */
    if (timer < 300) timer = 300;
    last_look_change = time(0);
    pace_off(&pace_st);          /* a child may keep the view: start anew */
  }
  return ok;
}

/* for glyphs.c: auto mode's own word or camera is due (PACE_WORD,
   PACE_CAMERA): may it start?  In listen mode it waits until the view has
   been up 20 s, as a jump does */
int pace_glyph_turn(int what) {
  if (!auto_mode || !patch_change_active()) return 1;
  return pace_ask(&pace_st, rot_clock(), rule.rule, what);
}
void pace_glyph_shown(int what) { pace_shown(&pace_st, what); }

/* each frame at the safe point.  In auto mode with a patch that changes
   the look (listen mode), a view stays 20-40 s, then a whole new look
   comes: a child of liked looks or a random one, of another view unless
   the view is locked.  A jump in loudness brings it early, with a
   shorter melt */
static void pace_frame(void) {
  extern double sdl_blend_next;
  int from = rule.rule, why, tries, fill = delayed_fill;
  if (!auto_mode || !patch_change_active()) {
    pace_off(&pace_st);
    return;
  }
  why = pace_update(&pace_st, rot_clock(), rule.rule,
                    rot_active || glyph_auto_showing() || chimera_on,
                    pace_jump, breed_rnd);
  if (why == PACE_NONE) return;
  if (!rule_lock) breed_not_view = from;
  if (!maybe_breed(rule_lock != 0)) {
    /* distrib may pick the same view again; -rule may allow no other */
    for (tries = 0; tries < 40; tries++) {
      delayed_fill = fill;       /* a rejected view may have wanted noise */
      distrib(distrib_new | rule_lock, &rule, 0, 0);
      if (rule_lock || rule.rule != from) break;
    }
    distrib(distrib_new, 0, &cmap, 0);
    fade2cmap(&cmap);
    vivid_pick();
  }
  breed_not_view = -1;
  if (why == PACE_JUMP) sdl_blend_next = PACE_JUMP_MELT;
  last_look_change = time(0);
  pace_restart(&pace_st, rot_clock(), rule.rule, breed_rnd);
}
#endif

#if sdl_bomb
#define ROT_HELD rot_active    /* a cut rotation holds auto mode's changes */
/* ... and so does auto mode's own camera or word, which shows only in
   its view: auto mode's changes of view wait.  Palettes and drift go on,
   but in listen mode only during a rotation (timed_changes_allowed) */
#define VIEW_HELD (rot_active || glyph_auto_showing())
#else
#define ROT_HELD 0
#define VIEW_HELD 0
#endif

void self_play() {

  if (!self_play_enabled)
    return;

      if (0 >= timer && !timed_changes_allowed())
	 timer = 100;             /* listen mode: the pace changes the look */
      if (0 >= timer) {
	 int held = VIEW_HELD;   /* no changes of view; palette and drift go on */
#if sdl_bomb
	 last_look_change = time(0);
#endif
	 auto_mode = 1;
	 if (pop_back && !held) {
	    rule.rule = back_to;
	    pop_back = 0;
	    timer = 100;
	 } else if (permuting) {
	    permuting--;
	    cmap_permute_bits();
	    timer = 150;
	 } else if (flipper && (rule_rug_brain == rule.rule) && (R%10)) {
	    switch (flipper) {
	     case 1:
	       rule.brain++;
	       break;
	     case 2:
	       distrib(distrib_new|distrib_continuous|rule_lock, &rule, 0, 0);
	       break;
	     case 3:
	       rule.brain_shift =
		  (R%8) ? (rule.brain_shift + ((R&1) ? -1 : 1)) : 0;
	       break;
	    }
	    timer = 50;
	 } else if (flipper && !held && (rule_rug == rule.rule) && (R%5)) {
	    if (2 == flipper) {
	       rule.rule = rule_rug_image;
	       pop_back = 1;
	       back_to = rule_rug;
	       timer = (R%2) ? 4 : 30;
	       current_image = iclamp(current_image + 1,
				      rule.image_window_size);
	       drive_with_image(current_image);	       
	    }
	 } else if (flipper && (rule_rd == rule.rule) && (R%5)) {
	    timer = 100;
	    switch (flipper) {
	     case 1:
	       if (1) {
		  int im = seq_next_image(rule.seq);
		  file_to_image(im, current_image);
		  drive_with_image(current_image);
	       }
	       break;
	     case 2:
	       rule.brain = R;
	       break;
	     case 3:
	       rule.brain_shift = R;
	       break;
	    }
	 } else if (flipper && (rule_fuse == rule.rule) && (R%5)) {
	   rule.drift = (R%5) ? (R%2) : ((R%2)+2);
	   timer = 100;
	 } else if (flipper && !held && (rule_rug_image == rule.rule) && (R%5)) {
	    static here = 0;
	    /* create an echo */
	    if (here = 1-here) {
	       current_image = iclamp(current_image + 1,
				      rule.image_window_size);
	       drive_with_image(current_image);	       
	    }
	    timer = 100;
	    switch (flipper) {
	     case 0:
	       break;
	     case 1:
	       if (1) {
		  int im = seq_next_image(rule.seq);
		  file_to_image(im, current_image);
		  drive_with_image(current_image);
	       }
	       break;
	     case 2:
	       flip_image(rule_lock);
	       break;
	     case 3:
	       rule.rule = rule_rug;
	       pop_back = 1;
	       back_to = rule_rug_image;
	       timer = (R%2) ? 4 : 30;
	       break;
	    }
	 } else if (flipper && (rule_rotorug == rule.rule) && (R%5)) {
	    timer = 100;
	    switch (flipper) {
	     case 1:
	       p1 = R;
	       rule.flame_cp = flames[iclamp(p1, nflames)];
	       break;
	     case 2:
	       random_control_point(&rule.flame_cp);
	       break;
	    }
	 } else if (flipper && (rule_rug_rug == rule.rule) && (R%5)) {
	    distrib(distrib_new|distrib_continuous|rule_lock, &rule, 0, 0);
	    timer = 200;
	 } else if (R%2 && (frame - cmap_changed) > 200) {
	    /* ugh */
	    if (rule.rule == rule_acidlife1) {
	       cmap.cmap = cmap_split;
	       fade2cmap(&cmap);
	    } else if (rule.rule == rule_quad && R%3) {
	      cmap_permute_bits();
	    } else if (rule.rule == rule_fuse && R%4) {
	       cmap.cmap = cmap_mono;
	       fade2cmap(&cmap);
	    } else {
	       if (frame > 10000 && !(R%20)) {
		  cmap_permute_bits();
		  permuting = 7;
	       } else {
		  distrib(distrib_new, 0, &cmap, 0);
		  fade2cmap(&cmap);
	       }
	    }
	    timer = 300;
	    cmap_changed = frame;
	 } else if (rule.rule == rule_quad && R%4) {
	   rule.brain++;
	   timer = 200;
	 } else if (R%4 && !held) {
	    int t = rule_lock;
	    /* this is the same condition as used for overdrive */
	    if (3 == flipper)
	       t |= distrib_rule_lock;
#if sdl_bomb
	    if (!maybe_breed((t & distrib_rule_lock) != 0))   /* sometimes a child of liked looks */
	       distrib(distrib_new | t, &rule, 0, 0);
#else
	    distrib(distrib_new | t, &rule, 0, 0);
#endif
	    timer = 300;
	    /* ugh */
	    if (rule.rule == rule_acidlife1) {
	       cmap.cmap = cmap_split;
	       fade2cmap(&cmap);
	    }
	 } else {
		if (rule.rule == rule_rd ||
			rule.rule == rule_rd2) {
			timer = 100;
		} else {
			distrib(distrib_new, 0, 0, &fill2);
			delayed_fill = 1;
			timer = 300;
		}
	 }
	 if (rule.rule == rule_quad) {
	   timer = timer / 4;
	   }
	 flipper = (frame >> 7) & 0x3;
	 if (!(R%20))
	    overdrive_speed = 5 + R%10 + R%20;
	 if (3 == flipper && !auto_rule)
	    timer = overdrive_speed;
      }

      if (auto_mode && !(R%500)) image_dst = !image_dst;
      if (auto_mode && !(frame%1000) && timed_changes_allowed() && !ROT_HELD) {
	 rule.seq[0] = R;
	 seq_start(rule.seq);
      }

      /* i really don't know how much i like this stuff */
      if (1) {
	 int tween;
	 static int tab1[] = {3000, 200, 100, 50};
	 static int tab2[] = {10000, 200, 100, 50};
	 if (auto_mode && !ROT_HELD)
	    switch (rule.rule) {
	     case rule_slip:
	     case rule_fuse:
	       if (!(R%tab1[image_rate]))
		  image_rate = R&3;
	       break;
	     default:
	       if (frame < 10000)
		  image_rate = 0;
	       else if (!(R%tab2[image_rate]))
		  image_rate = R&3;
	       break;
	    }
	 if (image_rate && !ROT_HELD) {
	    tween = 1 << ((3-image_rate) * 3);
	    if (!(frame%tween)) {
	       if ((3 == flipper2) && (frame > 20000)) {
		  if (image_dst)
		     image_to_heat(pick_image(&rule), &fb, &board[dbuf]);
		  else
		     image_to_heat(pick_image(&rule), &fb, &board2[dbuf]);
	       } else {
		  double_board(image_dst, &board[dbuf], rule_symmetry(rule.rule));
		  if (flipper2&1)
		     image_dst = 1-image_dst;
	       }
	    }
	 }
      }

}

void
display_manual()
{
  char buf[1000];
  sprintf(buf, "/usr/bin/less %smanual.txt", DATA_DIR);
#if sdl_bomb
  sdl_display_manual();
#endif
#if xws_bomb && vga_bomb
  if (running_x)
#endif
#if xws_bomb
  {
    system(buf);
  }
#endif
#if xws_bomb && vga_bomb
  else
#endif
#if vga_bomb
  {
    vga_setmode(TEXT);
    system(buf);
    vga_setmode(G320x200x256);
    image8_set_cmap(0, 256, current_cmap);
  }
#endif
}

void param_tweeking(int key) {
  /* parameter tweeking */
  switch (key) {
    /* boy this is really dumb */
  case '0': case '1': case '2': case '3': case '4':
  case '5': case '6': case '7': case '8': case '9':
    param = 10 * param + (key - '0');
    break;
  case '\n':
    *gparam = param;
    param = 0;
    changed_gparam(gparam);
    break;
  case '.':
  incr:
  (*gparam)++;
  changed_gparam(gparam);
  break;
  case ',':
    (*gparam)--;
    changed_gparam(gparam);
    break;

#define dogparm(field) \
    if (gparam == &(field)) goto incr; gparam = &(field); break;

  case 'q': dogparm(cmap.index);
  case 'w': dogparm(rule.speed_beat_size);
  case 'e': dogparm(rule.speed_beat_speed);
  case 'r': dogparm(rule.speed_base);
  case 't': dogparm(rule.image_window_size);
  case 'y': dogparm(rule.seq[0]);
  case 'u': dogparm(rule.remap);
    /* should skip patterns without enough bits */
  case 'i': dogparm(rule.mask);
  case 'o': dogparm(p1); break;
  case 'p': dogparm(rule.bsize);
  case '[':
  case ']': dogparm(rule.driver_slowdown);
  case '\\':dogparm(rule.search_time);
  case '{': dogparm(rule.hot);
  case '}': dogparm(rule.cool);
  case '|': dogparm(rule.brain);
  case 'P': dogparm(rule.brain_shift);
  case 'O': dogparm(rule.cycle_bkg);
  case 'I': dogparm(rule.randomized_underflow);
  case 5:   dogparm(rule.fastflip_rate);


  case 'a':
    if (rule_rug == rule.rule)
      rule.rule = rule_rug2;
    else if (rule_rug2 == rule.rule)
      rule.rule = rule_rug3;
    else
      rule.rule = rule_rug;
    break;
  case 's':
    rule.rule = rule_rug_image;
    break;
  case 'd':
    if (rule.rule == rule_rd)
      rule.rule = rule_rd2;
    else
      rule.rule =  rule_rd;
    break;
  case 'f':
    if (rule.rule == rule_rotorug)
      rule.drift++;
    else
      rule.rule = rule_rotorug;
    break;
  case 'g':
    if (rule.rule == rule_acidlife2)
      rule.rule = rule_acidlife1;
    else
      rule.rule = rule_acidlife2;
    break;
  case 'h':
    rule.rule = rule_rug_multi;
    break;
  case 'j':
    if (rule.rule == rule_rug_anneal)
      rule.rule = rule_rug_anneal2;
    else
      rule.rule = rule_rug_anneal;
    break;
  case 'k':
    rule.rule = rule_slip;
    break;
  case 'l':
    rule.rule = rule_rug_rug;
    break;
  case ';':
    rule.rule = rule_rug_brain;
    break;
  case '\'':
    if (rule.rule == rule_shade)
      rule.rule = rule_wave;
    else
      rule.rule = rule_shade;
    break;
  case 'A':
    rule.rule = rule_static;
    break;

  case 'F':
    if (rule.rule == rule_fuse)
      rule.drift++;
    else
      rule.rule = rule_fuse;
    break;
  case 'G':
    rule.rule = rule_quad;
    break;
  case 'L':
    rule_lock = rule_lock ? 0 : distrib_rule_lock;
    break;

  case 'z':
    distrib(distrib_new | distrib_continuous | rule_lock, &rule, 0, 0);
    break;
  case 'x':
    if (rule_fuse == rule.rule)
      scramble += 4;
    else {
      distrib(distrib_new, 0, 0, &fill2);
      delayed_fill = 1;
    }
    break;
  case 'c':
    distrib(distrib_new, 0, &cmap, 0);
    fade2cmap(&cmap);
    break;
  case 'v':
    switch (rule.rule) {
    case rule_rug:
    case rule_rug2:
      bomb_pulse();
      break;
    case rule_rug_image:
      current_image = iclamp(current_image + 1,
			     rule.image_window_size);
      drive_with_image(current_image);
      break;
    case rule_rug_rug:
      bomb_pulse_driver();
      break;
    case rule_rotorug:
      if (1) {
	int i;
	random_control_point(&rule.flame_cp);
	for (i = 0; i < flame_nspan; i++)
	  random_control_point(rule.flame_span+i);
	pick_liss_coefs();
	init_rotate();
	for (i = 0; i < MAXRHYTHM; i++)
	  rule.rhythm[i] = (R%3 + 1)*8;
      }
      break;
    default:
      rule.brain++;
      break;
    case rule_fuse:
      rotate_images();
      file_to_image(seq_next_image(rule.seq), 0);
      break;
    }
    break;
  case 'b':
    switch (rule.rule) {
    case rule_rug_brain:
      rule.brain_shift = rule.brain_shift ? 0 : (R%7);
      break;
    case rule_rug_multi:
      rule.brain_shift++;
      break;
    default:
    case rule_rd:
      /* maybe this should use seq_next_image, or at least
	 we want the capability (maybe use m) */
      file_to_image(p1++, current_image);
      drive_with_image(current_image);
      break;
    }
    break;
  case 'n':
    rule.speed_beat_size = rule.speed_beat_size ? 0 : (R%22);
    rule.speed_beat_speed = (R%3) ? (5 + R%10) : (30 + R%30);
    break;
  case 'm':
    if (rule_rug_image == rule.rule) {
      int im = seq_next_image(rule.seq);
      file_to_image(im, current_image);
      drive_with_image(current_image);
    } else
      rule.brain_shift++;
    break;
	     
  case '/':
    drive_with_image(current_image);
    break;
  case '?':
    display_manual();
    break;
  case '-':
    *gparam = - (*gparam);
    changed_gparam(gparam);
    break;
  case '=':
    write_fb_ppm(&fb);
    break;
  case 22: /* ^V */
#if use_mpeg
    if (periodic_write) {
      mpeg_end();
      periodic_write = 0;
    } else {
      char buf[20];
      sprintf(buf, "dribble/%03d.mpg", frame);
      mpeg_begin(320, 200, buf);
      periodic_write = 1;
    }
#elif use_quicktime
    if (periodic_write) {
      quicktime_close(qt_file);
      periodic_write = 0;
    } else {
      char buf[20];
      sprintf(buf, "%05d.mov", frame);
      qt_file = quicktime_open(buf, 0, 1);
      if (NULL == qt_file) {
	  perror(buf);
      } else {
	  if (use_jpeg) {
	      quicktime_set_video(qt_file, 1, 320, 200, 30, QUICKTIME_JPEG);
	      quicktime_set_jpeg(qt_file, 95, 0);
	  } else
	      quicktime_set_video(qt_file, 1, 320, 200, 30, QUICKTIME_RAW);
	  periodic_write = 1;
      }
    }
#else
    periodic_write = 10 - periodic_write;
#endif
    break;
  case 'Z':
    flip_image(rule_lock);
    break;
  case 'X':
    /* X = zcm */
    distrib(distrib_new | distrib_continuous | rule_lock, &rule, &cmap, 0);
    init_rotate();
    if (rule.rule == rule_acidlife1)
      cmap.cmap = cmap_split;
    fade2cmap(&cmap);
    random_control_point(&rule.flame_cp);
    pick_liss_coefs();
    break;
  case 'Q':
    timer = 10;
    break;
  case 'W':
    pulse_cmap_white();
    break;
  case 'E':
    pulse_cmap_black();
    break;
  case 'R':
    pulse_cmap_rotate();
    break;
  case 'T':
    brighten_cmap();
    break;
  case 'D':
    cmap_permute_bits();
    break;
  case 'V':
    rule.brain = 0;
    rule.brain_shift = 0;
    rule.drift--;
    break;
  case 'C':
    invert_board();
    break;
  case 'N':
    if (1) {
      extern smooth_checkers;
      smooth_checkers = 1;
    }
    break;
  case 'S':
    switch (cmap.cmap) {
    case cmap_plain: cmap.cmap = cmap_loop; break;
    case cmap_loop: cmap.cmap = cmap_path; break;
    case cmap_path: cmap.cmap = cmap_plain; break;
    }
    fade2cmap(&cmap);
    break;
  case 'Y':
    cool(&fb);
    break;
  case 'U':
    warm(&fb);
    break;
  case 'H':
    double_board(1, &board[dbuf], rule_symmetry(rule.rule));
    break;
  case 'J':
    double_board(0, &board[dbuf], rule_symmetry(rule.rule));
    break;
  case 2:		/* ^B */
    rotate_images();
    file_to_image(R, current_image);
    drive_with_image(current_image);
    break;
  case 15:	/* ^O */
    rotate_images();
    file_to_image(R, 0);
    break;
  case 26:	/* ^Z */
    random_image_set();
    break;
  case 14:	/* ^N */
    if (recording) {
      fclose(recording);
      recording = NULL;
    } else {
      char buf[30];
      sprintf(buf, "clip-%02d.scm", nrecords++);
      recording = fopen(buf, "w");
      if (!recording)
	perror("fopen");
    }
    break;
  case 'M':
	  if (rule.rule == rule_rotorug) {
         rule.flame_cp = flames[iclamp(p1, nflames)];
	  } else {
		 rule.brain_shift = 0;
	  }
    break;
  case 9:		/* ^I */
    image_to_heat(pick_image(&rule), &fb, &board[dbuf]);
    image_dst = 1;
    break;
  case 21:	/* ^U */
    image_to_heat(pick_image(&rule), &fb, &board2[dbuf]);
    image_dst = 0;
    break;
  case 25:	/* ^Y */
    image_rate = (image_rate+1)&0x3;
    break;

    /*
      for rbd's ballet music
      case 'P':
      rule.speed = -1;
      rule.speed_base = -1;
      rule.mask = 767;
      rule.driver_slowdown = 9;
      cmap.cmap = cmap_loop;
      fade2cmap(&cmap);
      break;
      case 'O':
      rule.speed = -1;
      rule.speed_base = -1;
      rule.mask = 1023;
      rule.driver_slowdown = 60;
      cmap.cmap = cmap_plain;
      cmap.index = 58;
      fade2cmap(&cmap);
      break;
      case 'K':
      cmap.cmap = cmap_mono;
      fade2cmap(&cmap);
      break;
      case 'J':
      cmap.cmap = cmap_heat;
      fade2cmap(&cmap);
      break;
      */
  case 'B':
    cmap.cmap = cmap_black;
    fade2cmap(&cmap);
    break;
  case 18:	/* ^R */
    dtime++;
    if (dtime == 8)
      dtime = 1;
    break;
	    
  default:
    printf("unknown key = %d\n", key);
    break;
  }
}

/* says which keyboard organ is active.  pressing an organ's digit again
   goes back to the standard organ */
static const char *organ_hint[4] = {
  "standard keys",
  "mood organ: a-n are presets (2 or 1 returns)",
  "shape organ: keys pick glyphs (3 or 1 returns)",
  "color organ: keys pick palettes (4 or 1 returns)"
};

#if sdl_bomb
void sdl_message(const char *fmt, ...);
#endif

static void set_organ(int m) {
  kbd_mode = (m == kbd_mode && m != 0) ? 0 : m;
#if sdl_bomb
  sdl_message("%s", organ_hint[kbd_mode]);
#endif
}

void mood_organ(int key) {
  switch (key) {
  case 'a':
    rule.rule = rule_rug;
    rule.speed = -1;
    rule.speed_base = -1;
    rule.mask = 255;
    rule.remap = 0;
    rule.randomized_underflow = 1;
    rule.speed_beat_size = 0;
    rule.hot = 1;
    rule.cool = 100;
    cmap.cmap = cmap_plain;
    fade2cmap(&cmap);
    break;
  case 'b':
    rule.rule = rule_rug_image;
    rule.speed = -1;
    rule.mask = 255;
    rule.remap = 0;
    rule.randomized_underflow = 1;
    rule.speed_base = -1;
    rule.speed_beat_size = 10;
    rule.speed_beat_speed = 50;
    rule.hot = 1;
    rule.cool = 100;
    cmap.cmap = cmap_plain;
    fade2cmap(&cmap);
    break;
  case 'c':
    rule.rule = rule_rug;
    rule.speed = -1;
    rule.speed_base = -1;
    rule.randomized_underflow = 0;
    rule.mask = 759;
    rule.remap = 0;
    rule.hot = 1;
    rule.cool = 20;
    rule.speed_beat_size = 0;
    break;
  case 'd':
    rule.rule = rule_rug2;
    rule.speed = -1;
    rule.randomized_underflow = 1;
    rule.mask = 1023;
    rule.remap = 0;
    rule.hot = 6;
    rule.cool = 32;
    rule.speed_base = -1;
    rule.speed_beat_size = 0;
    fill2.fill = fill_vnoise;
    fill_board(&fill2);
    break;
  case 'e':
    rule.rule = rule_rug;
    rule.speed = -1;
    rule.speed_base = -1;
    rule.mask = 1791;
    rule.randomized_underflow = 1;
    rule.hot = 6;
    rule.remap = 0;
    rule.cool = 2;
    rule.speed_beat_size = 0;
    fill2.fill = fill_noise;
    fill_board(&fill2);
    break;
  case 'f':
    rule.rule = rule_rug_image;
    rule.speed = -1;
    rule.mask = 255;
    rule.remap = 0;
    rule.randomized_underflow = 1;
    rule.speed_base = -1;
    rule.speed_beat_size = 0;
    file_to_image(p1++, current_image);
    drive_with_image(current_image);
    fill2.fill = fill_noise;
    fill_board(&fill2);
    break;
  case 'g':
    rule.rule = rule_rd;
    rule.brain = 0;
    rule.brain_shift = 0;
    fill2.fill = fill_noise;
    fill_board(&fill2);
    cmap.cmap = cmap_loop;
    fade2cmap(&cmap);
    break;
  case 'h':
    rule.rule = rule_rd;
    rule.brain = 1;
    rule.brain_shift = 3;
    fill2.fill = fill_noise;
    fill_board(&fill2);
    cmap.cmap = cmap_loop;
    fade2cmap(&cmap);
    break;
  case 'i':
    rule.rule = rule_rd;
    rule.brain = 1;
    rule.brain_shift = 5;
    fill2.fill = fill_noise;
    fill_board(&fill2);
    file_to_image(p1++, current_image);
    drive_with_image(current_image);
    cmap.cmap = cmap_loop;
    fade2cmap(&cmap);
    break;
  case 'j':
    rule.rule = rule_rotorug;
    rule.speed = -18;
    rule.speed_base = -18;
    rule.speed_beat_size = 0;
    rule.mask = 367;
    rule.remap = 1;
    rule.drift = 0;
    rule.drift_speed = 13;
    rule.bsize = 47;
    cmap.cmap = cmap_plain;
    fade2cmap(&cmap);
    break;
  case 'k':
    rule.rule = rule_rotorug;
    rule.mask = 255;
    rule.speed = -1;
    rule.speed_base = -1;
    rule.speed_beat_size = 0;
    rule.drift = 4;
    rule.drift_speed = 10;
    rule.bsize = 56;
    rule.remap = 0;
    cmap.cmap = cmap_plain;
    fade2cmap(&cmap);
    break;
  case 'l':
    rule.rule = rule_rotorug;
    rule.mask = 509;
    rule.speed_beat_size = 0;
    rule.speed = -11;
    rule.speed_base = -11;
    rule.drift = 8;
    rule.drift_speed = 8;
    rule.bsize = 89;
    rule.remap = 0;
    cmap.cmap = cmap_plain;
    fade2cmap(&cmap);
    break;
  case 'm':
    rule.rule = rule_acidlife2;
    rule.mask = 1919;
    rule.speed_beat_size = 9;
    rule.speed_beat_speed = 40;
    rule.speed_base = -2;
    rule.speed = -2;
    rule.brain = 0;
    break;
  case 'n':
    rule.rule = rule_acidlife1;
    rule.mask = 511;
    rule.brain = 0;
    rule.speed_base = -19;
    rule.speed = -19;
    cmap.cmap = cmap_split;
    fade2cmap(&cmap);
    fill2.fill = fill_noise;
    fill_board(&fill2);
    break;
  default:
#if sdl_bomb
    sdl_message("%s", organ_hint[1]);
#else
    printf("undefined mood = %d\n", key);
#endif
    break;
  }
}


void
bomb_work()
{

  sprintf(status_string+20, "%d %d %d", rule.speed, rule.mask, cmap.index);

  {
    double e = end_timer();
    double goal_fps;
    if (e > 0) {
      fps = 1.0/e;


      sprintf(status_string, "%04.1lf ", fps);
      goal_fps = argd("fps", 80);
#if sdl_bomb
      goal_fps = sdl_frame_rate(goal_fps);
#endif
      if (fps > goal_fps) {
	delay = (1/goal_fps - e);

#if defined(linux) || defined(__APPLE__) || sdl_bomb
	if (stabilize_fps) {
#if !sdl_bomb
	  usleep((int)(delay * 1e6));
#endif
	  fps = goal_fps;
	}
#endif
      }
#if sdl_bomb
      /* wake so that the picture is ready on an even beat (steady.c) */
      if (stabilize_fps) {
	double w = steady_wait(tune_step_next(fps), sdl_now(), 1 / goal_fps);
	framelog_mark(FL_OTHER);
	if (w > 0) usleep((int)(w * 1e6));
	framelog_mark(FL_SLEEP);
      }
      steady_woke(sdl_now());
#endif
    }
    begin_timer();
  }


	  
   if (pulse) {
	 pulse = 0;
	 rule.floor = 0;
   } else {
	   int n = rule.hot + rule.cool;
	   if (0 == n) rule.floor = 0;
	   else rule.floor = (frame % n) > rule.hot;
   }

      if (periodic_write &&
	  0 == (frame % periodic_write)) {
#if use_mpeg
	 write_fb_mpeg(&fb);
#elif use_quicktime
	 write_fb_quicktime(&fb);
#else
	 write_fb_ppm(&fb);
#endif
      }

      if (rule.rule == rule_fuse
	  && rule.fastflip_rate
	  && --fastflip<=0) {
	fastflip = rule.fastflip_rate;
	rotate_images();
	file_to_image(seq_next_image(rule.seq), 0);
      }

      {
	int boring = run_hist(&fb);
	if (rule.rule == rule_fuse && (1 == iclamp(rule.drift, fuse_ndrifts))) {
	  extern double avg_pix;
	  if (avg_pix > 180.0) cool(&fb);
	} else if ( auto_mode && boring &&
		    frame - last_clear > 400) {

	  fill2.fill = fill_noise;
	  delayed_fill = 1;
	}
      }
#if sdl_bomb
      /* sound first, right before the organ steps and the frame is drawn,
	 so a hit shows on this frame rather than after the next sleep */
      rot_notes();             /* before the sound frame clears them */
      framelog_mark(FL_OTHER);
      sdl_frame(frame);
      framelog_mark(FL_SOUND);
#endif
  
      step_cmap();
	  

#if win_bomb || sdl_bomb
	  if (1) {
		  extern int mouse_down, mouse_x, mouse_y;
		  if (mouse_down) {
			  do_mouse(mouse_x, mouse_y);
		  }
	  }
#endif
#if mac_bomb
      if (1) {
        Point p;
        EventRecord gEvent;
        if (GetOSEvent( mDownMask, &gEvent) || StillDown()) {
           GetMouse(&p);
           do_mouse(p.h, p.v);
         }
         GetOSEvent( mUpMask, &gEvent);
      }
#endif

#if sdl_bomb
      {
      /* -tune can make a view's organ step less (or more) often than the
	 screen redraws */
      int organ_steps = tune_organ_steps(fps);
      steady_kind(organ_steps > 0);
      int symb_steps = organ_steps;
      framelog_mark(FL_OTHER);
      while (organ_steps-- > 0)
#endif
      switch (rule.rule) {
       case rule_rug:
	 step_rule_rug(frame, &rule, &fb);
	 break;
       case rule_rug2:
	 step_rule_rug2(frame, &rule, &fb);
	 break;
       case rule_rug3:
	 step_rule_rug3(frame, &rule, &fb);
	 break;
       case rule_static:
	 step_rule_static(frame, &rule, &fb);
	 break;
       case rule_rotorug:
	 step_rule_rotorug(frame, &rule, &fb);
	 break;
       case rule_acidlife1:
	 step_rule_acidlife1(frame, &rule, &fb);
	 break;
       case rule_acidlife2:
	 step_rule_acidlife2(frame, &rule, &fb);
	 break;
       case rule_rug_anneal:
	 step_rule_rug_anneal(frame, &rule, &fb);
	 break;
       case rule_rug_anneal2:
	 step_rule_rug_anneal2(frame, &rule, &fb);
	 break;
       case rule_rug_rug:
	 step_rule_rug_rug(frame, &rule, &fb);
	 break;
       case rule_rug_brain:
	 step_rule_rug_brain(frame, &rule, &fb);
	 break;
       case rule_shade:
	 step_rule_shade(frame, &rule, &fb);
	 break;
       case rule_wave:
	 step_rule_wave(frame, &rule, &fb);
	 break;
       case rule_rug_image:
	 step_rule_rug_image(frame, &rule, &fb);
	 break;
       case rule_slip:
	 step_rule_slip(frame, &rule, &fb);
	 break;
       case rule_fuse:
	 step_rule_fuse(frame, &rule, &fb);
	 break;
       case rule_iris:
	 step_rule_iris(frame, &rule, &fb);
	 break;
       case rule_garden:
	 step_rule_garden(frame, &rule, &fb);
	 break;
       case rule_ribbons:
	 step_rule_ribbons(frame, &rule, &fb);
	 break;
       case rule_rug_multi:
	 step_rule_rug_multi(frame, &rule, &fb);
	 break;
       case rule_rd:
	 step_rule_rd(frame, &rule, &fb);
	 break;
       case rule_rd2:
	 step_rule_rd2(frame, &rule, &fb);
	 break;
       case rule_quad:
	 step_rule_quad(frame, &rule, &fb);
	 /*step_rule_quad(frame, &rule, &fb);*/
	 break;
       default:
	 printf("bad rule: %d\n", rule.rule);
	 step_rule_rug(frame, &rule, &fb);
	 break;
      }
#if sdl_bomb
      symbiote_frame(symb_steps);
      rot_frame(symb_steps);
      framelog_mark(FL_VIEW);
      }
#endif

      frame++;
      timer = timer - adjust_speed(dtime);
      old_rule = rule.rule;

		 if (pulse_driver) {
			 pulse_driver = 0;
			 rule.driver_slowdown = 0;
		 }

      if (((key = bomb_getkey()) > 0) && keyboard_enabled) {
	 if (key != 6) {           /* ^F only shows the status */
	    timer = 100000;
	    auto_mode = 0;
	    image_rate = 0;
	 }
	 /* kbd_mode independent controls */
	 switch (key) {
	  case ' ':
	    auto_rule = 0;
	    distrib(distrib_new | rule_lock, &rule, &cmap, &fill2);
	    fade2cmap(&cmap);
	    delayed_fill = 1;
	    timer = 2000;
	    break;
	  case '`':
	    print_state(&rule);
	    break;
	  case 6: /* ^F */
		display_fps = !display_fps;
		break;

	  case '1':
	    set_organ(0);
	    break;
	  case '2':
	    set_organ(1);
	    break;
	  case '3':
	    set_organ(2);
	    break;
	  case '4':
	    set_organ(3);
	    break;
		  
	  case 27:
	  case 3:
	    bomb_exit();
	    break;
	  default:
	    switch (kbd_mode) {
	     case 0:
		   param_tweeking(key);
	       break;
	     case 1:
		   mood_organ(key);
	       break;
	     case 2:
	       /* image organ */
	       file_to_image(key, current_image);
	       drive_with_image(current_image);
	       break;
	     case 3:
	       /* color organ */
	       cmap.index = (key>>1)%ncmaps;
	       cmap.cmap = (key&1) ? cmap_plain : cmap_loop;
	       fade2cmap(&cmap);
	       break;
	    }	    
	 }
      }
#ifndef wbomb
	  self_play();
#endif


      flipper = (frame >> 9) & 0x3;
      flipper2 = (frame >> 10) & 0x3;

#if sdl_bomb
      if (section_pending) do_section_change();
      if (breed_pending) {           /* F8, here so change_rules sees it */
	 extern int breed_pending;
	 int sdl_message_no_likes(void);
	 breed_pending = 0;
	 breed_pending_key = 1;
	 if (rot_active) rot_end();  /* the performer chose a child */
	 if (!bomb_breed(1)) sdl_message_no_likes();
	 breed_pending_key = 0;
      }
      pace_frame();
      bomb_cross_frame();
      if (tune_pending_rule >= 0) {
	 rule.rule = tune_pending_rule;
	 tune_pending_rule = -1;
      }
      rot_auto_frame();
      if (rot_test_hook && test_env("BOMB_TEST")) rot_test_hook();
      if (rot_cut_frame) rot_cut_frame = 0;   /* a cut brought its boards */
      else
#endif
      change_rules(old_rule, rule.rule, &fb);

      if (delayed_fill) {
	      fill_board(&fill2);
	      delayed_fill = 0;
	 	  last_clear = frame;
      }
#if !use_sioux
     image8_flush();
#endif

      if (1) {
         int s;         
  
         if (rule.rule == rule_rotorug) {
           if (sound_present) {
             s = get_beat(1);
#if sdl_bomb
             {   /* the frame count, or back again after a big bass hit */
               static double clock = 0;
               static int last = 0;
               extern double sound_travel_way;
               clock += (frame - last) * sound_travel_way;
               last = frame;
               rule.drift_time = clock + 1000 + 2*s;
             }
#else
             rule.drift_time = frame + 1000 + 2*s;
#endif
             rule.drift_speed = s;
		   } else 
			 rule.drift_time += rule.drift_speed;
         } else {
             s = get_beat(0);
#if sdl_bomb
             rot_beat = s;
#endif
			 // rule.drift_speed = s;
             if (sound_present) {
#if sdl_bomb
               /* a patch's speed is steady, not a brief beat bump, so it
                  pushes about a tenth as hard: 0..5 at full loudness */
               extern int patch_speed_active;
               if (patch_speed_active)
                 rule.speed = rule.speed_base - (rule.speed_beat_size * s / 40);
               else
#endif
               rule.speed = rule.speed_base - (rule.speed_beat_size * s / 3);
           } else if (0 == rule.speed_beat_speed) {
               rule.speed = rule.speed_base;  /* avoid dividing by zero */
           } else {
               rule.speed = (int)(rule.speed_base + 0.5 * rule.speed_beat_size *
	  	       sin(2.0 * M_PI * frame / rule.speed_beat_speed));
	  }
	}

#if mac_bomb
        if (0) {
            Rect r;
            r.top = 0;
            r.bottom = 100;
            r.left = 0;
            r.right = 800;
            if (frame%800 == 0)
               EraseRect(&r);
            PenNormal();
            MoveTo(frame%800, 50+s);
            LineTo(frame%800, 50+0);
         }
#endif

	
      }
}

void
bomb_clear(int c) {
	fill2.fill = c;
    delayed_fill = 1;
}

void
bomb_pulse() {
	rule.floor = 0;
	rule.cool = 999999;
	pulse = 1;
}

void
bomb_pulse_driver() {
	rule.driver_slowdown = -1;
	pulse_driver = 1;
}
void bomb_set_flame(int r) {
	if (-1 == r) {
	   random_control_point(&rule.flame_cp);
	   pick_liss_coefs();
	} else {
	   rule.flame_cp = flames[iclamp(r, nflames)];
	}
}
void bomb_set_rule(int r) { rule.rule = r; }
void bomb_set_speed(int r) {
	rule.speed = r;
	rule.speed_base = r;
    rule.speed_beat_size = 0;
}
void bomb_set_mask(int r) { rule.mask = r; }
void bomb_set_pen_size(int r) { rule.bsize = r; }
void bomb_set_drift(int r) { rule.drift = r; }
void bomb_set_brain(int r) { rule.brain = r; }
void bomb_set_brain_shift(int r) { rule.brain_shift = r; }
void bomb_set_drift_speed(int r) { rule.drift_speed = r; }
void bomb_set_randomized_underflow(int r) { rule.randomized_underflow = r; }
void bomb_set_color(int r) { cmap.index = r; fade2cmap(&cmap); }
void bomb_set_color_type(int r) { cmap.cmap = r; fade2cmap(&cmap); }
void bomb_set_cycle_background(int r) {rule.cycle_bkg = r;}
void bomb_set_remap_colors(int r) {rule.remap = r;}

#if !win_bomb

#if use_guile

#define gh_void (gh_int2scm(0))

SCM
c_bomb_work(SCM s_n) {
  int n = gh_scm2int(s_n);
  int i;

  for (i = 0; i < n; i++) {
    gh_defer_ints();
    bomb_work();
    gh_allow_ints();
  }

 return gh_void;
}

SCM
c_fill_board(SCM s_fill) {
  int n = gh_scm2int(s_fill);
  fill2.fill = n;
  gh_defer_ints();
  fill_board(&fill2);
  gh_allow_ints();
  return gh_void;
}

SCM
c_set_color(SCM s_color) {
  int c;
  gh_defer_ints();
  c = gh_scm2int(s_color);
  bomb_set_color(iclamp(c, ncmaps));
  gh_allow_ints();
  return gh_void;
}

SCM
c_set_color_type(SCM s_color) {
  gh_defer_ints();
  bomb_set_color_type(gh_scm2int(s_color));
  gh_allow_ints();
  return gh_void;
}

SCM
c_pulse() {
  bomb_pulse();
  return gh_void;
}

SCM
c_pulse_driver() {
  bomb_pulse_driver();
  return gh_void;
}

SCM
c_get_flame_cp() {
  char buf[4000];
  gh_defer_ints();
  buf[0] = 0;
  sprint_control_point(buf, &rule.flame_cp, 0);
  gh_allow_ints();
  return gh_str2scm(buf, strlen(buf));
}

SCM
c_set_flame_cp(SCM s_s) {
  char *s = gh_scm2newstr(s_s, NULL);
  gh_defer_ints();
  parse_control_point(&s, &rule.flame_cp);
  gh_allow_ints();
  return gh_void;
}

SCM
c_random_flame_dir() {
  pick_liss_coefs();
  return gh_void;
}

SCM
c_random_flame_cp() {
  random_control_point(&rule.flame_cp);
  return gh_void;
}

SCM
c_get_flame_dir() {
  char buf[4000];
  gh_defer_ints();
  buf[0] = 0;
  sprint_control_point(buf, &cc_direction, 0);
  gh_allow_ints();
  return gh_str2scm(buf, strlen(buf));
}

SCM
c_set_flame_dir(SCM s_s) {
  char *s = gh_scm2newstr(s_s, NULL);
  gh_defer_ints();
  parse_control_point(&s, &cc_direction);
  normalize_liss_coefs();
  gh_allow_ints();
  return gh_void;
}

SCM
c_srandom(SCM s_s) {
  int seed = gh_scm2int(s_s);
  srandom(seed);
  return gh_void;
}

SCM
c_set_drift_time(SCM s_var) {
  int n = gh_scm2double(s_var);
  rule.drift_time = n;
  return gh_void;
}

SCM
c_get_drift_time() {
  return gh_double2scm(rule.drift_time);
}

SCM
c_file_to_image(SCM s_im, SCM s_n) {
  int im = gh_scm2int(s_im);
  int n = gh_scm2int(s_n);
  file_to_image(im, n);
  return gh_void;
}

SCM
c_drive_with_image(s_n) {
  int n = gh_scm2int(s_n);
  drive_with_image(n);
  return gh_void;
}

/* fails why? */
#define make_var(loc_name, name) \
SCM \
c_var_ ## name(SCM s_var) { \
  if (NULL == s_var) \
    return gh_int2scm(loc_name); \
  loc_name = gh_scm2int(s_var); \
  return gh_void; \
}

#define make_get_set(loc_name, name) \
\
SCM \
c_set_ ## name(SCM s_var) {\
  int n = gh_scm2int(s_var);\
  loc_name = n;\
  return gh_void;\
}\
  \
SCM \
c_get_ ## name() {\
  return gh_int2scm(rule.rule);\
}



make_get_set(rule.rule, rule)
make_get_set(rule.speed, speed)
make_get_set(rule.mask, mask)
make_get_set(rule.randomized_underflow, randomized_underflow)
make_get_set(rule.cycle_bkg, cycle_bkg)
make_get_set(rule.remap, remap)
make_get_set(rule.floor, floor)
make_get_set(rule.driver_slowdown, driver_slowdown)
make_get_set(rule.brain, brain)
make_get_set(rule.brain_shift, brain_shift)
make_get_set(rule.drift, drift)
make_get_set(rule.drift_speed, drift_speed)
make_get_set(rule.bsize, bsize)
make_get_set(rule.hot, hot)
make_get_set(rule.cool, cool)

void
main_prog(int argc, char *argv[])
{

  bomb_init();
      
  gh_new_procedure1_0("bomb-do-frame", c_bomb_work);
  gh_new_procedure1_0("bomb-fill", c_fill_board);
  gh_new_procedure0_0("bomb-pulse", c_pulse);
  gh_new_procedure0_0("bomb-pulse-driver", c_pulse_driver);

  gh_new_procedure1_0("bomb-set-color", c_set_color);
  gh_new_procedure1_0("bomb-set-color-type", c_set_color_type);

#if 0
  gh_new_procedure0_1("bomb-rule", c_var_rule);
#endif

  gh_new_procedure1_0("bomb-set-rule", c_set_rule);
  gh_new_procedure0_0("bomb-get-rule", c_get_rule);
  gh_new_procedure1_0("bomb-set-speed", c_set_speed);
  gh_new_procedure0_0("bomb-get-speed", c_get_speed);
  gh_new_procedure1_0("bomb-set-mask", c_set_mask);
  gh_new_procedure0_0("bomb-get-mask", c_get_mask);
  gh_new_procedure1_0("bomb-set-randomized-underflow", c_set_randomized_underflow);
  gh_new_procedure0_0("bomb-get-randomized-underflow", c_get_randomized_underflow);
  gh_new_procedure1_0("bomb-set-remap", c_set_remap);
  gh_new_procedure0_0("bomb-get-remap", c_get_remap);
  gh_new_procedure1_0("bomb-set-floor", c_set_floor);
  gh_new_procedure0_0("bomb-get-floor", c_get_floor);
  gh_new_procedure1_0("bomb-set-driver-slowdown", c_set_driver_slowdown);
  gh_new_procedure0_0("bomb-get-driver-slowdown", c_get_driver_slowdown);
  gh_new_procedure1_0("bomb-set-brain", c_set_brain);
  gh_new_procedure0_0("bomb-get-brain", c_get_brain);
  gh_new_procedure1_0("bomb-set-brain-shift", c_set_brain_shift);
  gh_new_procedure0_0("bomb-get-brain-shift", c_get_brain_shift);
  gh_new_procedure1_0("bomb-set-drift", c_set_drift);
  gh_new_procedure0_0("bomb-get-drift", c_get_drift);
  gh_new_procedure1_0("bomb-set-drift-speed", c_set_drift_speed);
  gh_new_procedure0_0("bomb-get-drift-speed", c_get_drift_speed);
  gh_new_procedure1_0("bomb-set-pen-size", c_set_bsize);
  gh_new_procedure0_0("bomb-get-pen-size", c_get_bsize);
  gh_new_procedure1_0("bomb-set-hot", c_set_hot);
  gh_new_procedure0_0("bomb-get-hot", c_get_hot);
  gh_new_procedure1_0("bomb-set-cool", c_set_cool);
  gh_new_procedure0_0("bomb-get-cool", c_get_cool);
  gh_new_procedure1_0("bomb-set-cycle-bkg", c_set_cycle_bkg);
  gh_new_procedure0_0("bomb-get-cycle-bkg", c_get_cycle_bkg);
  gh_new_procedure1_0("bomb-set-flame-cp", c_set_flame_cp);
  gh_new_procedure0_0("bomb-get-flame-cp", c_get_flame_cp);
  gh_new_procedure1_0("bomb-set-flame-dir", c_set_flame_dir);
  gh_new_procedure0_0("bomb-get-flame-dir", c_get_flame_dir);
  gh_new_procedure1_0("bomb-set-drift-time", c_set_drift_time);
  gh_new_procedure0_0("bomb-get-drift-time", c_get_drift_time);

  gh_new_procedure0_0("bomb-random-flame-cp", c_random_flame_cp);
  gh_new_procedure0_0("bomb-random-flame-dir", c_random_flame_dir);
  gh_new_procedure1_0("bomb-srandom", c_srandom);

  gh_new_procedure1_0("bomb-drive-with-image", c_drive_with_image);
  gh_new_procedure2_0("bomb-file-to-image", c_file_to_image);

  gh_eval_str("(load \"bomb.scm\")");

  if (1 == argc) {
    while (1)
      bomb_work();
  } else {
    int i;
    char s[1000];
    for (i = 1; i < argc; i++) {
      sprintf(s, "(load \"%s\")", argv[i]);
      gh_eval_str(s);
    }
  }
}

void
main(int argc, char *argv[])
{
  gh_enter(argc, argv, main_prog);
}

#else
/* only look for the command line options in the X version of bomb */
/* allow display in root window, and take an optional magnification factor,
and allow tiling and take a tiling factor, and allow disabling of background
pixmap for faster running, but crappy expose event handling*/
#if !mac_bomb && !win_bomb
#if sdl_bomb
/* a file named on the command line, from the folder bomb was started in:
   bomb may go to its data folder later (sdl.c) */
static const char *full_path(const char *name) {
   char dir[4096], *p;
   if (*name == '/' || !getcwd(dir, sizeof dir)) return name;
   p = malloc(strlen(dir) + strlen(name) + 2);
   if (!p) return name;
   sprintf(p, "%s/%s", dir, name);
   return p;
}
#endif
int main(int argc,char *argv[])
{
char *endptr;
int tune = 0;

 argc--, argv++;
 while (argc > 0) 
   {
     if (strcmp(*argv, "-root") == 0)
       {
	 if ((multiply == -1) && (!do_tile))
	   multiply=0;
	 use_root = 1;
       }
     else if (strcmp(*argv, "-nobackpixmap") == 0)
       nobackpixmap=1;
     else if (strcmp(*argv, "-nosound") == 0)
       nosound=1;
#if sdl_bomb
     else if (strcmp(*argv, "-fullscreen") == 0)
       sdl_fullscreen=1;
     else if (strcmp(*argv, "-sounddev") == 0 && argc > 1) {
       argc--, argv++;
       sdl_sound_device = *argv;
     }
     else if (strcmp(*argv, "-patch") == 0 && argc > 1) {
       argc--, argv++;
       sound_load_patch_file(full_path(*argv));  /* says so if it can't */
     }
     else if (strcmp(*argv, "-steprate") == 0 && argc > 1) {
       extern double organ_rate;
       argc--, argv++;
       organ_rate = atof(*argv);
     }
     else if (strcmp(*argv, "-words") == 0 && argc > 1) {
       extern const char *glyph_words_path;
       argc--, argv++;
       glyph_words_path = full_path(*argv);
     }
     else if (strcmp(*argv, "-noautogain") == 0) {
       extern int sound_autogain_on;
       sound_autogain_on = 0;
     }
     else if (strcmp(*argv, "-nocut") == 0) {
       cut_enabled = 0;
     }
     else if (strcmp(*argv, "-noautocam") == 0) {
       extern int glyph_auto_camera;
       glyph_auto_camera = 0;
     }
     else if (strcmp(*argv, "-noautopictures") == 0) {
       extern int glyph_auto_moving;
       glyph_auto_moving = 0;
     }
     else if (strcmp(*argv, "-noautoeffects") == 0) {
       extern int fx_auto_on;
       fx_auto_on = 0;
     }
     else if (strcmp(*argv, "-noautowords") == 0) {
       extern int glyph_auto_words;
       glyph_auto_words = 0;
     }
     else if (strcmp(*argv, "-perform") == 0) {
       extern int sdl_quiet;
       sdl_quiet = 1;
     }
     else if (strcmp(*argv, "-nosync") == 0) {
       extern int sdl_sync;
       sdl_sync = 0;
     }
     else if (strcmp(*argv, "-framelog") == 0)
       framelog_on = 1;
     else if (strcmp(*argv, "-smooth") == 0) {
       extern int sdl_smooth;
       sdl_smooth = 1;
     }
     else if (strcmp(*argv, "-pixels") == 0) {
       extern int sdl_smooth;
       sdl_smooth = 0;
     }
     else if (strcmp(*argv, "-bands") == 0)
       sound_start_bands();
     else if (strcmp(*argv, "-classic") == 0)
       sound_start_classic();
     else if (strcmp(*argv, "-blend") == 0 && argc > 1) {
       extern double sdl_blend_secs;
       argc--, argv++;
       sdl_blend_secs = atof(*argv);
     }
     else if (strcmp(*argv, "-tune") == 0) {
       tune = 1;
     }
     else if (strcmp(*argv, "-listen") == 0) {
       if (analysis_has_aubio()) sound_start_listen();
       else fprintf(stderr, "listen mode needs aubio; starting in bands\n");
     }
     else if (strcmp(*argv, "-camera") == 0 && argc > 1) {
       argc--, argv++;
       sdl_camera_device = *argv;
     }
     else if ((strcmp(*argv, "-magnify") == 0 ||
               strcmp(*argv, "-multiply") == 0) && argc > 1) {
       argc--, argv++;
       sdl_scale = atoi(*argv);
       if (sdl_scale < 1) sdl_scale = 1;
     }
#endif
     else if (strcmp(*argv, "-randomstart") == 0)
       randomstart=1;
     else if (strcmp(*argv, "-noshm") == 0)
       use_shm=0;
#if use_quicktime
     else if (strcmp(*argv, "-jpeg") == 0)
       use_jpeg=1;
#endif
     else if (strcmp(*argv, "-window-id") == 0) {
       argc--, argv++;
       if (argc > 0) {
	 use_windowid = 1;
	 sscanf(argv[0], "%x", &windowid);
       } else
	 break;
     } else if (strcmp(*argv, "-tile") == 0)
       {
	 do_tile=1;
	 if (multiply == 0)
	   multiply=-1;
	 use_root = 1;

	 argc--, argv++;
	 if (argc > 0)
	   {
	     notiles = strtol(*argv,&endptr,10);
	     if ((**argv == '\0') || (*endptr  != '\0'))
	       argc++, argv--;
	   }
	 else
	   break;
		
       }
     else if ( (strcmp(*argv, "-magnify") == 0)  
	       || (strcmp(*argv, "-multiply") == 0) )
       {
	 argc--, argv++;
	 if (argc > 0)
	   {
	     multiply = strtol(*argv,&endptr,10);
	     if ((**argv == '\0') || (*endptr  != '\0'))
	       printf("multiply has to be followed by a number\n");
	   }
	 else
	   {
	     printf("multiply has to be followed by a number\n");
	     break;
	   }
       }
     else if ( !strcmp(*argv, "-quiet")) {
       /* redirect stderr and stdout to dev null */
       int d = open("/dev/null", O_WRONLY);
       if (-1 == d) {perror("open"); exit(1);}
       if (-1 == dup2(d, 1)) {perror("dup2"); exit(1);}
       if (-1 == dup2(d, 2)) {perror("dup2"); exit(1);}
     }
     else if ( !strcmp(*argv, "-rule")) {
       argc--, argv++;
       if (argc > 0) {
	 init_rule_mask(*argv);
       } 
       else
	 printf("rule requires an argument\n");
     }
     else {
       int want_help = !strcmp(*argv, "-help") || !strcmp(*argv, "--help")
                       || !strcmp(*argv, "-h");
       if (!want_help)
         fprintf(stderr,"unknown option %s\n",*argv);
       fprintf(stderr, "usage: "
	       "\n"
	       "  -root   causes the image to be displayed in the root window,\n"
	       "          automatically a single image is magnified to fit the screen\n"
	       "          and a backing pixmap is used.\n"
	       "\n"
	       "  -magnify x    causes the 320x200 image to be scaled by a factor of x.\n"
	       "\n"
	       "  -tile [x]     causes the image to be tiled on the root window, can be\n"
	       "                used in combination with magnify, without an argument\n"
	       "                enough tiles are created to cover the root, with an\n"
	       "                option an x by x grid of tiles centered on the center\n"
	       "                of the screen will be created, if the screen is filled\n"
	       "                automatically a backing pixmap is used.\n"
	       "\n"
	       "  -nobackpixmap    by default when the bomb images fill the screen a root\n"
	       "                   background image is created that layers the\n"
	       "                   background to allow seamless movement of windows\n"
	       "                   across a working bomb without blank areas appearing\n"
	       "                   and reappearing, but this can be slow especially\n"
	       "                   with a single large image.  so if this is too slow,\n"
	       "                   or if you dont want it use this feature use this\n"
	       "                   option.\n"
	       "\n"
	       "  -noshm     the MIT SHM is used by default if compiled in, use this if\n"
	       "             for some reason you dont want to use it.\n"
	       "\n"
	       "  -nosound   disable sound input, do not even open the /dev/dsp device.\n"
	       "\n"
	       "  -fullscreen   start full screen (toggle with cmd-f or F11).\n"
	       "\n"
	       "  -sounddev name   audio input to listen to (part of the device\n"
	       "                   name, e.g. -sounddev webcam).  default: system input.\n"
	       "\n"
	       "  -nosync          don't keep step with the display's refreshes\n"
	       "  -framelog        log frame times and what was on screen to\n"
	       "                   bomb-frames.jsonl, a line a second\n"
	       "  -steprate N      organ steps per second (default 30; 0 = every frame)\n"
	       "  -blend SECS      fluid transition between views, secs (default 1.8; 0 = cut)\n"
	       "  -pixels          start in the original 320x200 pixels, not smooth\n"
	       "                   (high-resolution) display; F5 toggles\n"
	       "  -perform         performance mode: messages go to the terminal; F9 toggles\n"
	       "  -words FILE      words auto mode shows now and then (default: the dictionary)\n"
	       "  -noautowords     auto mode shows no words\n"
	       "  -noautopictures  auto mode shows no moving pictures\n"
	       "  -noautoeffects   auto mode shows no mirrors or tunnel\n"
	       "  -noautocam       auto mode never turns the camera on\n"
	       "  -noautogain      no slow auto-gain on the sound input\n"
	       "  -nocut           start with cut rotation off; F10 toggles\n"
	       "  -tune            step through the views to set how fast each moves\n"
	       "                   ([ ] slower/faster, return ok, \\ music type);\n"
	       "                   kept in bomb-tune.txt, logged to bomb-tune.log\n"
	       "  -bands, -classic start in that sound mode, not in listen mode, which\n"
	       "                   follows the dynamics, tone and notes of any music\n"
	       "                   (^B cycles modes; listen needs aubio).\n"
	       "\n"
	       "  -patch file      start with a sound patch from a text file (see the\n"
	       "                   manual, ?).  bomb reloads it when the file changes.\n"
	       "\n"
	       "  -camera name     camera for ^W (part of its name, e.g. -camera C920).\n"
	       "                   default: the system's default camera.\n"
	       "\n"
	       "  -randomstart   do not melt the splash page - start with random mode.\n"
	       "\n"
	       "  -quiet     no output to stdout or stderr.  this is essential for use\n"
	       "             with xscreensaver!\n"
	       "\n"
	       "  -rule xxx  Run with a particular rule, depending on xxx.  available\n"
	       "             rules are acidlife, anneal, rugrug, static, flame, brain,\n"
	       "             image, shade, quad, fuse, wave, fuse, slip, rug, and rd.\n"
	       "             You may add them together, or subtract them, in which\n"
	       "             case, they become rules to avoid.  For example:\n"
	       "\n"
	       "    bomb -rule flame                    # flame mode only\n"
	       "    bomb -rule flame+image              # flame and image modes\n"
	       "    bomb -rule -static                  # any but static\n"
	       "    bomb -rule -static-fuse             # any but static or fuse \n");
       if (want_help) exit(0);
     }
     argc--, argv++;
   }
   bomb_init();
#if sdl_bomb
   sound_start_default();          /* it needs to know if there's an input */
   if (tune) tune_start();         /* its files are in the data folder */
#endif
   
   while (1) {
     bomb_work();
   }
   return 0;
}
#else
void
main()
{
   bomb_init();
   
   while (1) {
     bomb_work();
   }
}
#endif
#endif
void
message(char *s) {}
#endif

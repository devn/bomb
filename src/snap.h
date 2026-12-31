/* snap.h: small pictures of what is on screen, kept with a vote.  they are
   taken from bomb's own window, before any text is drawn on it */
#ifndef SNAP_H
#define SNAP_H
#include <SDL.h>

#define SNAP_N 3                /* one at once, and the rest SNAP_MS apart, */
#define SNAP_MS 700             /* to show how it moves */
#define SNAP_WIDTH 640          /* at most */

/* the next frames go to base-1.bmp, base-2.bmp ... */
void snap_start(const char *base);
/* each frame, when the picture is drawn but the text isn't */
void snap_frame(SDL_Renderer *r, Uint32 now);

#endif

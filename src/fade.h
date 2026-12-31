/* fade.h -- how fast the palette on screen closes in on the one wanted.

   A fade takes the same time however many pictures a second are shown. */
#ifndef FADE_H
#define FADE_H
/* the share of the way to go in a frame that comes secs after the last */
double fade_share(double secs);
/* how much of diff to go now: at least 1, so that a fade ends */
int fade_part(int diff, double share);
#endif

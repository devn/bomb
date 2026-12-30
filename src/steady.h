/* steady.h -- when to wake for each frame, so that pictures reach the screen
   at an even beat.

   Bomb draws more often than it steps its views, so some frames have much
   more to do than others.  It knows which kind comes next and how long that
   kind has been taking, and wakes that much before the picture is due.
   Times are in seconds, on any clock. */
#ifndef STEADY_H
#define STEADY_H

/* how long to sleep now.  heavy: the frame to come steps the view */
double steady_wait(int heavy, double now, double period);
void steady_woke(double now);
void steady_kind(int heavy);         /* what the frame turned out to be */
void steady_shown(double now);       /* its picture is about to go out */

#endif

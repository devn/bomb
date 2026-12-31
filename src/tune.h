/* tune.h: dialling in each view's speed with music playing (-tune) */
#ifndef TUNE_H
#define TUNE_H
#include "analysis.h"
extern int tune_active, tune_pending_rule;
void tune_start(void);
int tune_organ_steps(double fps);
int tune_step_next(double fps);
void tune_frame(const analysis_t *a, double fps);
const char *tune_key(int c, double fps);
void tune_status(char *line1, char *line2, int n, double fps);
void tune_poll(double fps);  /* once a frame */
extern double organ_rate;    /* -steprate: a view's steps per second */
extern long organ_steps_taken;
void tune_vote(int up);      /* F6, F7 */
void tune_watch(unsigned now); /* each frame, for the votes */
int tune_look_json(char *buf, int n);     /* what is on screen */
#endif

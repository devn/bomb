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
#endif

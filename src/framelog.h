/* -framelog: how evenly frames come, where their time goes, and what was
   on screen, as a line of JSON every second in bomb-frames.jsonl */
#ifndef FRAMELOG_H
#define FRAMELOG_H

/* where a frame's time goes.  FL_SCREEN is handing the picture over, which
   includes waiting for the display; FL_SLEEP is time to spare */
enum { FL_SOUND, FL_VIEW, FL_DRAW, FL_SCREEN, FL_EVENTS, FL_SLEEP, FL_OTHER, FL_N };

/* ---- the sums, with the time passed in ---- */
#define FL_MAXMS 200
typedef struct {
  int frames;
  double ms, worst;             /* all the frames; the longest one */
  double stage[FL_N], worst_stage[FL_N];
  int hist[FL_MAXMS + 1];       /* frames by whole ms */
  double cur[FL_N];             /* the frame under way */
} fl_sum_t;

void fl_add(fl_sum_t *s, int stage, double ms);
void fl_end(fl_sum_t *s);                    /* the frame is on screen */
double fl_quantile(const fl_sum_t *s, double q);
int fl_over(const fl_sum_t *s, int ms);      /* frames of at least ms */
void fl_clear(fl_sum_t *s);                  /* keeps the frame under way */
int fl_json(const fl_sum_t *s, char *buf, int n);   /* fields, no braces */

/* ---- the log ---- */
extern int framelog_on;
void framelog_mark(int stage);  /* the time since the last mark went here */
void framelog_frame(void);      /* the frame is on screen */

#endif

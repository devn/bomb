/* see framelog.h */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "framelog.h"

static const char *names[FL_N] =
  { "sound", "view", "draw", "screen", "events", "sleep", "other" };

void fl_add(fl_sum_t *s, int stage, double ms) {
  if (stage >= 0 && stage < FL_N && ms > 0) s->cur[stage] += ms;
}

void fl_end(fl_sum_t *s) {
  double ms = 0;
  int i, k;
  for (i = 0; i < FL_N; i++) { ms += s->cur[i]; s->stage[i] += s->cur[i]; }
  k = ms < FL_MAXMS ? (int) ms : FL_MAXMS;
  s->hist[k]++;
  s->frames++;
  s->ms += ms;
  if (ms > s->worst) {
    s->worst = ms;
    memcpy(s->worst_stage, s->cur, sizeof s->cur);
  }
  memset(s->cur, 0, sizeof s->cur);
}

double fl_quantile(const fl_sum_t *s, double q) {
  int i, n = 0;
  for (i = 0; i <= FL_MAXMS; i++)
    if ((n += s->hist[i]) > 0 && n >= q * s->frames) return i;
  return 0;
}

int fl_over(const fl_sum_t *s, int ms) {
  int i, n = 0;
  for (i = ms < 0 ? 0 : ms; i <= FL_MAXMS; i++) n += s->hist[i];
  return n;
}

void fl_clear(fl_sum_t *s) {
  double cur[FL_N];
  memcpy(cur, s->cur, sizeof cur);
  memset(s, 0, sizeof *s);
  memcpy(s->cur, cur, sizeof cur);
}

static int stages(const double *ms, double per, char *buf, int n) {
  int i, k = 0;
  for (i = 0; i < FL_N && k < n; i++)
    k += snprintf(buf + k, n - k, "%s\"%s\":%.1f", i ? "," : "", names[i],
                  ms[i] / per);
  return k;
}

int fl_json(const fl_sum_t *s, char *buf, int n) {
  double f = s->frames ? s->frames : 1;
  int k = snprintf(buf, n, "\"frames\":%d,\"fps\":%.1f,\"p5\":%.0f,\"p50\":%.0f,"
                   "\"p95\":%.0f,\"max\":%.1f,\"over25\":%d,\"over50\":%d,\"avg\":{",
                   s->frames, s->ms > 0 ? s->frames * 1000 / s->ms : 0,
                   fl_quantile(s, 0.05), fl_quantile(s, 0.5),
                   fl_quantile(s, 0.95), s->worst, fl_over(s, 25), fl_over(s, 50));
  if (k < n) k += stages(s->stage, f, buf + k, n - k);
  if (k < n) k += snprintf(buf + k, n - k, "},\"worst\":{");
  if (k < n) k += stages(s->worst_stage, 1, buf + k, n - k);
  if (k < n) k += snprintf(buf + k, n - k, "}");
  return k < n ? k : n - 1;
}

/* ---- the log ---- */
int framelog_on = 0;

#ifndef FRAMELOG_SUMS_ONLY
#include <SDL.h>
extern int sdl_fullscreen;
void sdl_display_info(int *hz, int *w, int *h);
int tune_look_json(char *buf, int n);        /* what is on screen (tune.c) */
static fl_sum_t now;
static Uint64 last = 0;
static FILE *file = 0;

static double since_last(void) {
  Uint64 t = SDL_GetPerformanceCounter();
  double ms = last ? (t - last) * 1000.0 / SDL_GetPerformanceFrequency() : 0;
  last = t;
  return ms;
}

static void stamp(char *buf, int n) {
  time_t t = time(0);
  strftime(buf, n, "%Y-%m-%dT%H:%M:%S", localtime(&t));
}

static void open_log(void) {
  char when[32];
  file = fopen("bomb-frames.jsonl", "a");
  if (!file) {
    fprintf(stderr, "can't write bomb-frames.jsonl\n");
    framelog_on = 0;
    return;
  }
  stamp(when, sizeof when);
  fprintf(file, "{\"time\":\"%s\",\"start\":1}\n", when);
}

void framelog_mark(int stage) {
  if (framelog_on) fl_add(&now, stage, since_last());
}

void framelog_frame(void) {
  char when[32], look[600], sums[600];
  int hz = 0, w = 0, h = 0;
  if (!framelog_on) return;
  fl_end(&now);
  if (now.ms < 1000) return;
  if (!file) open_log();
  if (!file) return;
  stamp(when, sizeof when);
  tune_look_json(look, sizeof look);
  fl_json(&now, sums, sizeof sums);
  /* the window can be resized or moved at any time, so on every line */
  sdl_display_info(&hz, &w, &h);
  fprintf(file, "{\"time\":\"%s\",\"hz\":%d,\"window\":[%d,%d],"
          "\"fullscreen\":%d,%s,%s}\n",
          when, hz, w, h, sdl_fullscreen, look, sums);
  fflush(file);
  fl_clear(&now);
}
#endif
